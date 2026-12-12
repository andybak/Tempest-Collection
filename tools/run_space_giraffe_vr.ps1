param(
    [Parameter(Mandatory=$true)][string]$GameDirectory,
    [switch]$Preview,
    [switch]$Probe,
    [ValidateRange(1,4)][int]$RenderScale = 4,
    [ValidateRange(0.1,20)][float]$Distance = 1.0,
    [ValidateRange(0.00001,1)][float]$Scale = 0.002,
    [ValidateRange(0,7200)][int]$Frames = 0,
    [ValidateRange(-180,180)][float]$PreviewYaw = 0,
    [ValidateRange(0,7200)][int]$PreviewTurnFrame = 0,
    [ValidateRange(-2,2)][float]$PreviewX = 0,
    [string]$SteamExecutable
)
$ErrorActionPreference='Stop'
$projectRoot=Split-Path -Parent $PSScriptRoot
$gamePath=(Resolve-Path -LiteralPath $GameDirectory).Path
$exe=Join-Path $gamePath 'SpaceGiraffePC.exe'
$helper=Join-Path $projectRoot 'build\sg\d3d9.dll'
$installed=Join-Path $gamePath 'd3d9.dll'
$activation=Join-Path $gamePath 'sg_vr.txt'
$loader=Join-Path $projectRoot 'build\sg\openxr_loader.dll'
$installedLoader=Join-Path $gamePath 'openxr_loader.dll'
$enabled=Join-Path $projectRoot 'build\sg\openxr_enabled.txt'
if(-not(Test-Path -LiteralPath $exe)){throw 'SpaceGiraffePC.exe was not found in GameDirectory.'}
if(-not(Test-Path -LiteralPath $helper)){throw 'Build the Space Giraffe helper first.'}
if(Get-Process -Name SpaceGiraffePC -ErrorAction SilentlyContinue){throw 'Close Space Giraffe before starting VR.'}
foreach($file in @($activation,(Join-Path $gamePath 'sg_render_probe.txt'))){
    if(Test-Path -LiteralPath $file){throw "An activation file already exists: $file"}
}
$hasXR=(Test-Path -LiteralPath $enabled) -and ([string](Get-Content -LiteralPath $enabled -TotalCount 1)).Trim() -eq '1'
if(-not $Preview -and -not $hasXR){throw 'Build with tools\build_sg_helper.bat --openxr <SDK-root> first.'}
if($hasXR -and -not(Test-Path -LiteralPath $loader)){throw 'The built 32-bit OpenXR loader DLL is missing.'}
if(-not $SteamExecutable){$SteamExecutable=(Get-ItemProperty -LiteralPath 'HKCU:\Software\Valve\Steam').SteamExe}
if(-not(Test-Path -LiteralPath $SteamExecutable)){throw 'Supply Steam.exe using -SteamExecutable.'}
$runName='stereo-{0}-{1}' -f (Get-Date -Format 'yyyyMMdd-HHmmss'),([guid]::NewGuid().ToString('N').Substring(0,6))
$run=Join-Path $projectRoot "logs\sg-vr\$runName"
New-Item -ItemType Directory -Force -Path $run|Out-Null
$files=@(@{Source=$helper;Target=$installed;Backup=(Join-Path $run 'original-d3d9.dll')})
if($hasXR){$files+=@{Source=$loader;Target=$installedLoader;Backup=(Join-Path $run 'original-openxr_loader.dll')}}
foreach($file in $files){
    $file.HadOriginal=Test-Path -LiteralPath $file.Target
    $file.Hash=(Get-FileHash -LiteralPath $file.Source -Algorithm SHA256).Hash
    $file.Deployed=$false
    if($file.HadOriginal){Copy-Item -LiteralPath $file.Target -Destination $file.Backup}
}
$culture=[Globalization.CultureInfo]::InvariantCulture
$mode=if($Preview){'preview'}else{'openxr'}
$text=@("mode = $mode",('scale = {0}' -f $Scale.ToString($culture)),
    ('distance = {0}' -f $Distance.ToString($culture)),"render_scale = $RenderScale","capture_frames = $Frames","capture_dir = $run",
    ('preview_yaw = {0}' -f $PreviewYaw.ToString($culture)),('preview_x = {0}' -f $PreviewX.ToString($culture)))
$text+="preview_turn_frame = $PreviewTurnFrame"
if($Probe){$text+='capture_targets = 1'}
if(-not $Preview){
    . (Join-Path $PSScriptRoot 'openxr_layer_compat.ps1')
    foreach($variable in Get-OpenXRLayerDisableVariables32){$text+="disable_layer = $variable"}
}
$probeActivation=Join-Path $gamePath 'sg_render_probe.txt'
$probeText=@($run,'0','7200')
$process=$null;$markerCreated=$false;$probeCreated=$false
try{
    foreach($file in $files){Copy-Item -LiteralPath $file.Source -Destination $file.Target;$file.Deployed=$true}
    Set-Content -LiteralPath $activation -Value $text -Encoding utf8;$markerCreated=$true
    if($Probe){Set-Content -LiteralPath $probeActivation -Value $probeText -Encoding utf8;$probeCreated=$true}
    Write-Host "VR run folder: $run"
    Write-Host "Starting Space Giraffe in $mode mode. F9 recenters OpenXR; close the game normally to finish."
    Start-Process -FilePath $SteamExecutable -ArgumentList @('-applaunch','27800') -WindowStyle Hidden
    $deadline=(Get-Date).AddSeconds(120)
    do{
        $candidate=Get-Process -Name SpaceGiraffePC -ErrorAction SilentlyContinue|
            Where-Object{$_.Path -eq $exe}|Select-Object -First 1
        if($candidate){$process=$candidate;break}
        Start-Sleep -Seconds 1
    }while((Get-Date) -lt $deadline)
    if(-not $process){throw 'Steam did not start the selected game copy.'}
    $captureDeadline=(Get-Date).AddMinutes(4)
    while(-not $process.WaitForExit(1000)){
        if($Frames -gt 0 -and (Get-Date) -gt $captureDeadline){throw 'Stereo capture timed out.'}
    }
    if($Frames -gt 0 -and -not(Test-Path -LiteralPath (Join-Path $run 'mirror.bmp'))){
        throw 'Stereo capture did not produce an image; inspect sg_helper.log in the run folder.'
    }
}finally{
    if($process -and -not $process.HasExited){$null=$process.CloseMainWindow();$null=$process.WaitForExit(5000)}
    $log=Join-Path $gamePath 'sg_helper.log'
    if(Test-Path -LiteralPath $log){Copy-Item -LiteralPath $log -Destination (Join-Path $run 'sg_helper.log')}
    if($markerCreated -and (Test-Path -LiteralPath $activation)){
        $current=(Get-Content -LiteralPath $activation)-join "`n"
        if($current -eq ($text-join "`n")){Remove-Item -LiteralPath $activation}
        else{Write-Warning 'VR activation changed during the run; it was preserved.'}
    }
    if($probeCreated -and (Test-Path -LiteralPath $probeActivation)){
        $current=(Get-Content -LiteralPath $probeActivation)-join "`n"
        if($current -eq ($probeText-join "`n")){Remove-Item -LiteralPath $probeActivation}
        else{Write-Warning 'Render probe activation changed during the run; it was preserved.'}
    }
    foreach($file in $files){
        if(-not $file.Deployed -or -not(Test-Path -LiteralPath $file.Target)){continue}
        if($process -and -not $process.HasExited){Write-Warning "Game is still active; restore from $($file.Backup) after closing it."}
        elseif((Get-FileHash -LiteralPath $file.Target -Algorithm SHA256).Hash -ne $file.Hash){
            Write-Warning "File changed during the run; original preserved at $($file.Backup)."
        }elseif($file.HadOriginal){Copy-Item -LiteralPath $file.Backup -Destination $file.Target}
        else{Remove-Item -LiteralPath $file.Target}
    }
    Write-Host 'Finished restoring unchanged deployment files.'
}
