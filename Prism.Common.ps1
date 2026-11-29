# Shared helpers. Compatible with Windows PowerShell 5.1 and PowerShell 7.
Set-StrictMode -Version 2.0
$ErrorActionPreference = 'Stop'

function Get-PrismConfigurations {
    param([string]$Codec = 'prism_experimental', [string[]]$Profiles = @(), [switch]$AllProfiles)
    $map = [ordered]@{
        prism_baseline = @('fast', 'full', 'numeric', 'surface')
        prism_experimental = @('fast', 'full', 'numeric', 'surface')
        alternatives = @('subset', 'span', 'tree', 'sort')
        frontier = @('orbit', 'odd', 'constraint', 'direct', 'transpose')
    }
    $defaults = @{ prism_baseline='fast'; prism_experimental='fast'; alternatives='subset'; frontier='direct' }
    if ($Codec -eq 'all' -and $Profiles.Count -gt 0) { throw 'Use -Profiles with one -Codec, or use -AllProfiles.' }
    $names = if ($Codec -eq 'all') { @($map.Keys) } else { @($Codec) }
    foreach ($name in $names) {
        if (-not $map.Contains($name)) { throw "Unknown codec: $name" }
        $chosen = if ($AllProfiles) { @($map[$name]) } elseif ($Profiles.Count -gt 0) { $Profiles } else { @($defaults[$name]) }
        foreach ($profile in $chosen) {
            if ($map[$name] -notcontains $profile) { throw "Unsupported profile '$profile' for $name" }
            [pscustomobject]@{ Codec=$name; Profile=$profile; Exe=(Join-Path $PSScriptRoot ($name + '.exe')) }
        }
    }
}
function Invoke-PrismMeasured {
    param([string]$Executable, [string[]]$Arguments)
    $helper = Join-Path $PSScriptRoot 'measure_win.exe'
    if (-not (Test-Path -LiteralPath $Executable -PathType Leaf)) { throw "Missing executable: $Executable" }
    if (-not (Test-Path -LiteralPath $helper -PathType Leaf)) { throw "Missing measurement helper: $helper" }
    $output = & $helper $Executable @Arguments
    $helperExit = $LASTEXITCODE
    if ($helperExit -ne 0) { throw "Measurement helper failed ($helperExit). See the Windows error above." }
    $measurement = ($output -join [Environment]::NewLine) | ConvertFrom-Json
    if ($measurement.ExitCode -ne 0) { throw "Codec failed with exit code $($measurement.ExitCode): $Executable" }
    return $measurement
}
function Get-PrismMedian {
    param([double[]]$Values)
    $sorted = @($Values | Sort-Object)
    if ($sorted.Count -eq 0) { return $null }
    $middle = [int][Math]::Floor($sorted.Count / 2)
    if (($sorted.Count % 2) -eq 1) { return $sorted[$middle] }
    return ($sorted[$middle - 1] + $sorted[$middle]) / 2.0
}
