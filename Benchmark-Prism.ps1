#requires -Version 5.1
[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)][string[]]$InputPath,
    [ValidateSet('prism_baseline','prism_experimental','alternatives','frontier','all')][string]$Codec='prism_experimental',
    [string[]]$Profiles=@(),
    [switch]$AllProfiles,
    [ValidateRange(1,100)][int]$Repetitions=3,
    [switch]$Recurse,
    [string]$OutputDirectory=(Join-Path (Get-Location) ('Prism-results-' + (Get-Date -Format 'yyyyMMdd-HHmmss')))
)
. (Join-Path $PSScriptRoot 'Prism.Common.ps1')
$configurations = @(Get-PrismConfigurations -Codec $Codec -Profiles $Profiles -AllProfiles:$AllProfiles)
$files = @(
    foreach ($path in $InputPath) {
        $item = Get-Item -LiteralPath $path -ErrorAction Stop
        if ($item.PSIsContainer) { Get-ChildItem -LiteralPath $item.FullName -File -Recurse:$Recurse }
        else { $item }
    }
) | Sort-Object -Property FullName -Unique
$files = @($files)
if ($files.Count -eq 0) { throw 'No input files were found.' }
# Snapshot input list before creating output files. Never write into an input file.
[void][IO.Directory]::CreateDirectory([IO.Path]::GetFullPath($OutputDirectory))
$OutputDirectory = [IO.Path]::GetFullPath($OutputDirectory)
$runId = [Guid]::NewGuid().ToString('N')
$temp = Join-Path ([IO.Path]::GetTempPath()) ('Prism-bench-' + $runId)
[void][IO.Directory]::CreateDirectory($temp)
$rows = New-Object 'System.Collections.Generic.List[object]'
$summary = New-Object 'System.Collections.Generic.List[object]'
$csv = Join-Path $OutputDirectory ('runs-' + $runId + '.csv')
$json = Join-Path $OutputDirectory ('runs-' + $runId + '.json')
try {
    foreach ($file in $files) {
        $source = $file.FullName
        $originalSize = [long]$file.Length
        $originalHash = (Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash
        foreach ($configuration in $configurations) {
            $group = New-Object 'System.Collections.Generic.List[object]'
            for ($repeat=1; $repeat -le $Repetitions; $repeat++) {
                $packed = Join-Path $temp 'trial.packed'
                $restored = Join-Path $temp 'trial.restored'
                Write-Host ("{0} / {1}:{2} / run {3}/{4}" -f $file.Name,$configuration.Codec,$configuration.Profile,$repeat,$Repetitions)
                $enc = Invoke-PrismMeasured -Executable $configuration.Exe -Arguments @('c',$source,$packed,$configuration.Profile)
                $dec = Invoke-PrismMeasured -Executable $configuration.Exe -Arguments @('d',$packed,$restored)
                $compressedSize = [long](Get-Item -LiteralPath $packed).Length
                $restoredSize = [long](Get-Item -LiteralPath $restored).Length
                $restoredHash = (Get-FileHash -LiteralPath $restored -Algorithm SHA256).Hash
                $verified = ($originalHash -eq $restoredHash -and $originalSize -eq $restoredSize)
                $row = [pscustomobject][ordered]@{
                    Input=$source; Codec=$configuration.Codec; Profile=$configuration.Profile; Run=$repeat
                    OriginalBytes=$originalSize; CompressedBytes=$compressedSize
                    RatioOriginalOverCompressed=([double]$originalSize / $compressedSize)
                    EncodeMBps=([double]$originalSize / 1000000.0 / $enc.WallSeconds)
                    DecodeMBps=([double]$originalSize / 1000000.0 / $dec.WallSeconds)
                    EncodeWallSeconds=$enc.WallSeconds; DecodeWallSeconds=$dec.WallSeconds
                    EncodeCpuSeconds=$enc.CpuSeconds; DecodeCpuSeconds=$dec.CpuSeconds
                    EncodeUserSeconds=$enc.UserSeconds; DecodeUserSeconds=$dec.UserSeconds
                    EncodeKernelSeconds=$enc.KernelSeconds; DecodeKernelSeconds=$dec.KernelSeconds
                    EncodeCpuPercentOneCore=$enc.CpuPercentOneCore; DecodeCpuPercentOneCore=$dec.CpuPercentOneCore
                    EncodePeakCommitBytes=$enc.PeakCommitBytes; DecodePeakCommitBytes=$dec.PeakCommitBytes
                    OriginalSHA256=$originalHash; RestoredSHA256=$restoredHash; Verified=$verified
                }
                $rows.Add($row); $group.Add($row)
                # Save each completed run so an interruption does not lose earlier measurements.
                $row | Export-Csv -LiteralPath $csv -NoTypeInformation -Append -Encoding UTF8
                if (-not $verified) { throw "SHA-256/size verification failed for $source" }
            }
            $summary.Add([pscustomobject][ordered]@{
                Input=$source; Codec=$configuration.Codec; Profile=$configuration.Profile
                OriginalBytes=$originalSize; CompressedBytes=$group[0].CompressedBytes
                RatioOriginalOverCompressed=$group[0].RatioOriginalOverCompressed
                MedianEncodeMBps=(Get-PrismMedian -Values @($group | ForEach-Object { $_.EncodeMBps }))
                MedianDecodeMBps=(Get-PrismMedian -Values @($group | ForEach-Object { $_.DecodeMBps }))
                MedianEncodeCpuSeconds=(Get-PrismMedian -Values @($group | ForEach-Object { $_.EncodeCpuSeconds }))
                MedianDecodeCpuSeconds=(Get-PrismMedian -Values @($group | ForEach-Object { $_.DecodeCpuSeconds }))
                MaximumEncodePeakCommitBytes=($group | Measure-Object -Property EncodePeakCommitBytes -Maximum).Maximum
                MaximumDecodePeakCommitBytes=($group | Measure-Object -Property DecodePeakCommitBytes -Maximum).Maximum
                AllVerified=(@($group | Where-Object { -not $_.Verified }).Count -eq 0)
            })
        }
        if ((Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash -ne $originalHash) { throw "Input changed during measurement: $source" }
    }
    $summaryPath = Join-Path $OutputDirectory ('summary-' + $runId + '.csv')
    $summary | Export-Csv -LiteralPath $summaryPath -NoTypeInformation -Encoding UTF8
    $summary | Format-Table Codec,Profile,OriginalBytes,CompressedBytes,MedianEncodeMBps,MedianDecodeMBps,AllVerified -AutoSize
    Write-Host "Measurements: $csv"
    Write-Host "Summary: $summaryPath"
    if (@($rows | Where-Object { $null -eq $_.EncodePeakCommitBytes -or $null -eq $_.DecodePeakCommitBytes }).Count -gt 0) {
        Write-Warning 'Some OS peak-memory counters were unavailable. Those fields are blank/null, not zero or estimates.'
    }
}
finally {
    ConvertTo-Json -InputObject @($rows.ToArray()) -Depth 6 | Set-Content -LiteralPath $json -Encoding UTF8
    Remove-Item -LiteralPath $temp -Recurse -Force -ErrorAction SilentlyContinue
}
