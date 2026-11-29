#requires -Version 5.1
[CmdletBinding()]
param(
    [string[]]$InputPath=@(),
    [ValidateSet('prism_baseline','prism_experimental','alternatives','frontier','all')][string]$Codec='all',
    [string[]]$Profiles=@(),
    [string]$OutputDirectory=(Join-Path (Get-Location) ('Prism-tests-' + (Get-Date -Format 'yyyyMMdd-HHmmss')))
)
. (Join-Path $PSScriptRoot 'Prism.Common.ps1')
$configurations = @(Get-PrismConfigurations -Codec $Codec -Profiles $Profiles -AllProfiles:($Profiles.Count -eq 0))
[void][IO.Directory]::CreateDirectory([IO.Path]::GetFullPath($OutputDirectory))
$OutputDirectory = [IO.Path]::GetFullPath($OutputDirectory)
$id = [Guid]::NewGuid().ToString('N')
$temp = Join-Path ([IO.Path]::GetTempPath()) ('Prism-test-' + $id)
[void][IO.Directory]::CreateDirectory($temp)
$results = New-Object 'System.Collections.Generic.List[object]'
$inputs = New-Object 'System.Collections.Generic.List[string]'
try {
    if ($InputPath.Count -gt 0) {
        foreach ($path in $InputPath) {
            $item = Get-Item -LiteralPath $path
            if ($item.PSIsContainer) { throw 'Test-RoundTrip expects files. Use Benchmark-Prism for a directory.' }
            $inputs.Add($item.FullName)
        }
    } else {
        # Tiny local correctness fixtures; no downloads and no large-file generation.
        $random = New-Object System.Random(497)
        foreach ($size in @(0,1,7,64,255,256,257,511,512,65535,65536,65537)) {
            foreach ($kind in @('random','constant','pattern')) {
                $bytes = New-Object byte[] $size
                if ($kind -eq 'random') { $random.NextBytes($bytes) }
                elseif ($kind -eq 'constant') { for ($i=0;$i -lt $size;$i++) { $bytes[$i]=43 } }
                else { for ($i=0;$i -lt $size;$i++) { $bytes[$i]=[byte](($i*$i+5*$i) % 256) } }
                $path = Join-Path $temp ("input-{0}-{1}.bin" -f $size,$kind)
                [IO.File]::WriteAllBytes($path,$bytes);$inputs.Add($path)
            }
        }
    }
    foreach ($source in $inputs) {
        $hash = (Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash
        $size = [long](Get-Item -LiteralPath $source).Length
        foreach ($configuration in $configurations) {
            $packed=Join-Path $temp 'packed.bin';$restored=Join-Path $temp 'restored.bin'
            $null = Invoke-PrismMeasured -Executable $configuration.Exe -Arguments @('c',$source,$packed,$configuration.Profile)
            $null = Invoke-PrismMeasured -Executable $configuration.Exe -Arguments @('d',$packed,$restored)
            $actual=(Get-FileHash -LiteralPath $restored -Algorithm SHA256).Hash
            $ok=($hash -eq $actual -and $size -eq (Get-Item -LiteralPath $restored).Length)
            $results.Add([pscustomobject]@{Input=[IO.Path]::GetFileName($source);Codec=$configuration.Codec;Profile=$configuration.Profile;OriginalBytes=$size;CompressedBytes=(Get-Item -LiteralPath $packed).Length;OriginalSHA256=$hash;RestoredSHA256=$actual;Verified=$ok})
            if (-not $ok) { throw "Round-trip mismatch: $source / $($configuration.Codec):$($configuration.Profile)" }
        }
        Write-Host ("Passed {0}: {1} profiles" -f [IO.Path]::GetFileName($source),$configurations.Count)
    }
    Write-Host ("PASS: {0} round trips, all SHA-256 hashes and sizes equal." -f $results.Count)
}
finally {
    $results | Export-Csv -LiteralPath (Join-Path $OutputDirectory ('roundtrips-' + $id + '.csv')) -NoTypeInformation -Encoding UTF8
    Remove-Item -LiteralPath $temp -Recurse -Force -ErrorAction SilentlyContinue
}
