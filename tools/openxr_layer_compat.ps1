# Read-only preflight for a 32-bit OpenXR application. No registry or layer files are changed.
function Get-OpenXRLayerDisableVariables32 {
    function Get-NativePEMachine([string]$Path) {
        $stream=$null;$reader=$null
        try {
            $stream=[IO.File]::Open($Path,[IO.FileMode]::Open,[IO.FileAccess]::Read,[IO.FileShare]::ReadWrite)
            $reader=[IO.BinaryReader]::new($stream)
            if($stream.Length -lt 64 -or $reader.ReadUInt16() -ne 0x5A4D){return $null}
            $stream.Position=0x3c;$offset=$reader.ReadInt32()
            if($offset -lt 0 -or $offset+6 -gt $stream.Length){return $null}
            $stream.Position=$offset
            if($reader.ReadUInt32() -ne 0x4550){return $null}
            return $reader.ReadUInt16()
        } catch { return $null }
        finally { if($reader){$reader.Dispose()}elseif($stream){$stream.Dispose()} }
    }
    $result=[Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
    foreach($hive in @([Microsoft.Win32.RegistryHive]::LocalMachine,[Microsoft.Win32.RegistryHive]::CurrentUser)){
        $base=$null;$key=$null
        try {
            $base=[Microsoft.Win32.RegistryKey]::OpenBaseKey($hive,[Microsoft.Win32.RegistryView]::Registry32)
            $key=$base.OpenSubKey('SOFTWARE\Khronos\OpenXR\1\ApiLayers\Implicit',$false)
            if(-not $key){continue}
            foreach($manifest in $key.GetValueNames()){
                if($key.GetValue($manifest) -ne 0 -or -not(Test-Path -LiteralPath $manifest)){continue}
                try {
                    $layer=(Get-Content -LiteralPath $manifest -Raw|ConvertFrom-Json).api_layer
                    $disable=[string]$layer.disable_environment
                    if($disable -notmatch '^[A-Za-z_][A-Za-z0-9_]{0,255}$'){continue}
                    $library=[string]$layer.library_path
                    if(-not [IO.Path]::IsPathRooted($library)){$library=Join-Path (Split-Path -Parent $manifest) $library}
                    $machine=Get-NativePEMachine $library
                    if($machine -in @(0x8664,0xAA64,0xA641,0xA64E)){
                        Write-Host "Skipping incompatible 32-bit OpenXR layer: $($layer.name)"
                        $null=$result.Add($disable)
                    }
                } catch { Write-Verbose "Could not inspect layer manifest: $manifest" }
            }
        } finally {if($key){$key.Dispose()};if($base){$base.Dispose()}}
    }
    return @($result|Sort-Object)
}
