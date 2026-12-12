param(
    [Parameter(Mandatory=$true)][string]$GameDirectory,
    [ValidateRange(120,7200)][int]$Frames = 3600,
    [string]$SteamExecutable
)
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
$gamePath = (Resolve-Path -LiteralPath $GameDirectory).Path
$exe = Join-Path $gamePath 'SpaceGiraffePC.exe'
$helper = Join-Path $projectRoot 'build\sg\d3d9.dll'
$installed = Join-Path $gamePath 'd3d9.dll'
$activation = Join-Path $gamePath 'sg_render_probe.txt'
if (-not (Test-Path -LiteralPath $exe)) { throw 'SpaceGiraffePC.exe was not found in GameDirectory.' }
if (-not (Test-Path -LiteralPath $helper)) { throw 'Build the helper first with tools\build_sg_helper.bat.' }
if (Get-CimInstance Win32_Process -Filter "Name = 'SpaceGiraffePC.exe'") {
    throw 'Close Space Giraffe before starting a rendering capture.'
}
if (Test-Path -LiteralPath $activation) { throw 'A probe activation file already exists; refusing to overwrite it.' }
if (Test-Path -LiteralPath (Join-Path $gamePath 'sg_vr.txt')) { throw 'A VR activation file already exists; close that deployment first.' }
if (-not $SteamExecutable) {
    $SteamExecutable = (Get-ItemProperty -LiteralPath 'HKCU:\Software\Valve\Steam').SteamExe
}
if (-not (Test-Path -LiteralPath $SteamExecutable)) { throw 'Supply the installed Steam.exe path with -SteamExecutable.' }
$runName = '{0}-{1}' -f (Get-Date -Format 'yyyyMMdd-HHmmss'),([guid]::NewGuid().ToString('N').Substring(0,6))
$capture = Join-Path $projectRoot "logs\sg-vr\$runName"
New-Item -ItemType Directory -Force -Path $capture | Out-Null
$hadHelper = Test-Path -LiteralPath $installed
$backup = Join-Path $capture 'original-d3d9.dll'
if ($hadHelper) { Copy-Item -LiteralPath $installed -Destination $backup }
$probeHash = (Get-FileHash -LiteralPath $helper -Algorithm SHA256).Hash
$loader = Join-Path $projectRoot 'build\sg\openxr_loader.dll'
$loaderTarget = Join-Path $gamePath 'openxr_loader.dll'
$loaderFlag = Join-Path $projectRoot 'build\sg\openxr_enabled.txt'
$copyLoader = (Test-Path -LiteralPath $loaderFlag) -and ([string](Get-Content -LiteralPath $loaderFlag -TotalCount 1)).Trim() -eq '1'
$hadLoader = Test-Path -LiteralPath $loaderTarget
$loaderBackup = Join-Path $capture 'original-openxr_loader.dll'
$loaderDeployed = $false
if ($copyLoader) {
    if (-not (Test-Path -LiteralPath $loader)) { throw 'The 32-bit OpenXR loader is missing from build\sg.' }
    $loaderHash = (Get-FileHash -LiteralPath $loader -Algorithm SHA256).Hash
    if ($hadLoader) { Copy-Item -LiteralPath $loaderTarget -Destination $loaderBackup }
}
$markerText = @($capture,'1',"$Frames")
$process = $null
$deployed = $false
$markerCreated = $false
try {
    Copy-Item -LiteralPath $helper -Destination $installed
    $deployed = $true
    if ($copyLoader) { Copy-Item -LiteralPath $loader -Destination $loaderTarget; $loaderDeployed = $true }
    Set-Content -LiteralPath $activation -Value $markerText -Encoding utf8
    $markerCreated = $true
    Write-Host "Capture folder: $capture"
    Write-Host 'Start a level and play normally. The probe closes the game when its frame limit is reached.'
    Start-Process -FilePath $SteamExecutable -ArgumentList @('-applaunch','27800') -WindowStyle Hidden
    $startDeadline = (Get-Date).AddSeconds(40)
    do {
        $candidate = Get-CimInstance Win32_Process -Filter "Name = 'SpaceGiraffePC.exe'" |
            Where-Object { $_.ExecutablePath -eq $exe } | Select-Object -First 1
        if ($candidate) { $process = Get-Process -Id $candidate.ProcessId; break }
        Start-Sleep -Seconds 1
    } while ((Get-Date) -lt $startDeadline)
    if (-not $process) { throw 'Steam did not start the selected installed copy.' }
    $deadline = (Get-Date).AddMinutes(4)
    $progressAt = (Get-Date).AddSeconds(15)
    while (-not $process.WaitForExit(1000)) {
        if ((Get-Date) -gt $deadline) { throw 'The capture timed out.' }
        if ((Get-Date) -gt $progressAt) {
            Write-Host 'Rendering capture is still running...'
            $progressAt = (Get-Date).AddSeconds(15)
        }
    }
    if (-not (Test-Path -LiteralPath (Join-Path $capture 'draws.jsonl'))) {
        throw 'No rendering capture was produced; inspect sg_helper.log and the Steam launch state.'
    }
    Write-Host 'Capture finished.'
} finally {
    if ($process -and -not $process.HasExited) {
        $null = $process.CloseMainWindow()
        $null = $process.WaitForExit(5000)
    }
    $log = Join-Path $gamePath 'sg_helper.log'
    if (Test-Path -LiteralPath $log) { Copy-Item -LiteralPath $log -Destination (Join-Path $capture 'sg_helper.log') }
    if ($markerCreated -and (Test-Path -LiteralPath $activation)) {
        $currentMarker = (Get-Content -LiteralPath $activation) -join "`n"
        if ($currentMarker -eq ($markerText -join "`n")) {
            Remove-Item -LiteralPath $activation
        } else { Write-Warning 'Probe activation changed during capture; it was preserved.' }
    }
    if ($deployed -and (Test-Path -LiteralPath $installed)) {
        if ($process -and -not $process.HasExited) {
            Write-Warning "The game is still running; restore its helper from $backup after closing it."
        } elseif ((Get-FileHash -LiteralPath $installed -Algorithm SHA256).Hash -ne $probeHash) {
            Write-Warning "The installed helper changed during capture; backup preserved at $backup."
        } elseif ($hadHelper) {
            Copy-Item -LiteralPath $backup -Destination $installed
            Write-Host 'Restored the original helper.'
        } else {
            Remove-Item -LiteralPath $installed
        }
    }
    if ($loaderDeployed -and (Test-Path -LiteralPath $loaderTarget)) {
        if ($process -and -not $process.HasExited) { Write-Warning "Game still running; loader backup is $loaderBackup." }
        elseif ((Get-FileHash -LiteralPath $loaderTarget -Algorithm SHA256).Hash -ne $loaderHash) {
            Write-Warning "OpenXR loader changed; backup preserved at $loaderBackup."
        } elseif ($hadLoader) { Copy-Item -LiteralPath $loaderBackup -Destination $loaderTarget }
        else { Remove-Item -LiteralPath $loaderTarget }
    }
}
