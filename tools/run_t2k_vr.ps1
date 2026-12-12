param(
    [Parameter(Mandatory=$true)][string]$Rom,
    [switch]$Preview,
    [ValidateRange(0.25,10)][float]$Distance = 1.5,
    [ValidateRange(0.001,0.2)][float]$Scale = 0.02,
    [string]$UserData
)
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
$executable = Join-Path $projectRoot 'build\t2k.exe'
if (-not (Test-Path -LiteralPath $executable)) { throw 'Build the t2k target first; see docs/T2K-VR.md.' }
$romPath = (Resolve-Path -LiteralPath $Rom).Path
if (-not $UserData) { $UserData = Join-Path $projectRoot 'build\userdata\vr' }
New-Item -ItemType Directory -Force -Path $UserData | Out-Null
$userPath = (Resolve-Path -LiteralPath $UserData).Path
$mode = if ($Preview) { '--vr-preview' } else { '--vr' }
$culture = [Globalization.CultureInfo]::InvariantCulture
$arguments = @(
    ('"{0}"' -f $romPath), $mode,
    ('--userdata="{0}"' -f $userPath),
    ('--vr-distance={0}' -f $Distance.ToString($culture)),
    ('--vr-scale={0}' -f $Scale.ToString($culture))
)
Write-Host "VR log: $(Join-Path $userPath 'vr-stderr.log')"
$process = Start-Process -FilePath $executable -ArgumentList $arguments -WorkingDirectory $projectRoot `
    -RedirectStandardOutput (Join-Path $userPath 'vr-stdout.log') `
    -RedirectStandardError (Join-Path $userPath 'vr-stderr.log') -PassThru -Wait
if ($process.ExitCode -ne 0) { throw "Tempest 2000 exited with code $($process.ExitCode); check the VR log." }
