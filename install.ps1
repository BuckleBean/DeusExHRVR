param([Parameter(Mandatory=$true)][string]$GameDirectory)
$ErrorActionPreference='Stop'
$gameRoot=(Resolve-Path -LiteralPath $GameDirectory).Path
$exe=Join-Path $gameRoot 'DXHRDC.exe'
if(!(Test-Path -LiteralPath $exe)){throw 'DXHRDC.exe not found.'}
if(Get-Process DXHRDC -ErrorAction SilentlyContinue){throw 'Close Deus Ex before installation.'}
if(Get-Process DeusExHRVRHost -ErrorAction SilentlyContinue){throw 'The VR companion (DeusExHRVRHost) is still running. End it in Task Manager or restart the computer, then run this again. Nothing was changed.'}
if((Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash -ne '8266B6B4A5BF25F2F4E8DE068AA3720F6289C962BB1C2BB70A7B1C111BA510A1'){throw 'This build is staged for the inspected Steam DXHRDC 2.0.66.0 executable only.'}
$payload=Join-Path $PSScriptRoot 'dist'
$files=@('d3d11.dll','atidxx32.dll','atiadlxy.dll','DeusExHRVR\DeusExHRVRHost.exe')
$shaderRoot=Join-Path $payload 'DeusExHRVR\shaders\dxhr'
if(Test-Path -LiteralPath (Join-Path $shaderRoot 'table.csv')){
    $files+='DeusExHRVR\shaders\dxhr\table.csv'
    foreach($shader in Get-ChildItem -LiteralPath (Join-Path $shaderRoot 'compiled') -Filter '*.cso' -File){
        if($shader.Name -notmatch '^[A-Za-z0-9_. -]+\.cso$'){throw 'Unexpected shader filename.'}
        $files+='DeusExHRVR\shaders\dxhr\compiled\'+$shader.Name
    }
}
foreach($f in $files){if(!(Test-Path -LiteralPath (Join-Path $payload $f))){throw "Missing payload: $f"}}
$backupRoot=Join-Path $gameRoot 'DeusExHRVR-backup'
$manifestPath=Join-Path $backupRoot 'install.json'
$regPath='HKCU:\Software\Eidos\Deus Ex: HRDC\Graphics'
$changes=@{EnableDirectX11=1;StereoMode=1;EnableVSync=0;AntiAliasingMode=0}
if(!(Test-Path -LiteralPath $regPath)){throw "The game's graphics settings were not found ($regPath). Start Deus Ex once without the mod, close it, then run this again. Nothing was changed."}
if(!(Test-Path -LiteralPath $manifestPath)) {
    New-Item -ItemType Directory -Path $backupRoot -Force | Out-Null
    $reg=Get-Item -LiteralPath $regPath
    $entries=@();$settings=@()
    foreach($f in $files){
        $target=Join-Path $gameRoot $f;$exists=Test-Path -LiteralPath $target
        if($exists){$dest=Join-Path $backupRoot $f;New-Item -ItemType Directory -Path (Split-Path $dest) -Force|Out-Null;Copy-Item -LiteralPath $target -Destination $dest}
        $entries+=@{path=$f;existed=$exists}
    }
    foreach($key in $changes.Keys){$exists=$reg.GetValueNames() -contains $key;$settings+=@{name=$key;existed=$exists;value=if($exists){$reg.GetValue($key)}else{$null}}}
    @{version=1;gameRoot=$gameRoot;files=$entries;settings=$settings} | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $manifestPath -Encoding utf8
}
# Extend an older installation's backup before installing newly added payloads.
$manifest=Get-Content -LiteralPath $manifestPath -Raw | ConvertFrom-Json
if($manifest.gameRoot -ne $gameRoot){throw 'Backup belongs to another game directory.'}
foreach($f in $files){
    if($f -in @($manifest.files.path)){continue}
    $target=Join-Path $gameRoot $f;$exists=Test-Path -LiteralPath $target
    if($exists){$dest=Join-Path $backupRoot $f;New-Item -ItemType Directory -Path (Split-Path $dest) -Force|Out-Null;Copy-Item -LiteralPath $target -Destination $dest}
    $manifest.files=@($manifest.files)+@([pscustomobject]@{path=$f;existed=$exists})
}
$manifest | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $manifestPath -Encoding utf8
# All of the files or none: the DLL and the companion must match. The files being
# replaced are set aside first, and put back if anything goes wrong.
$previous=Join-Path $backupRoot ('previous-'+[guid]::NewGuid().ToString('N'))
$had=@{};$touched=@()
foreach($f in $files){
    $target=Join-Path $gameRoot $f;$had[$f]=Test-Path -LiteralPath $target
    if($had[$f]){$dest=Join-Path $previous $f;New-Item -ItemType Directory -Path (Split-Path $dest) -Force|Out-Null;Copy-Item -LiteralPath $target -Destination $dest}
}
try {
    foreach($f in $files){
        $target=Join-Path $gameRoot $f;$source=Join-Path $payload $f
        New-Item -ItemType Directory -Path (Split-Path $target) -Force|Out-Null
        $touched+=$f
        Copy-Item -LiteralPath $source -Destination $target -Force
    }
    foreach($f in $files){
        if((Get-FileHash -LiteralPath (Join-Path $gameRoot $f) -Algorithm SHA256).Hash -ne (Get-FileHash -LiteralPath (Join-Path $payload $f) -Algorithm SHA256).Hash){throw "$f was not copied correctly."}
    }
} catch {
    $reason=$_.Exception.Message;$notRestored=@()
    foreach($f in $touched){
        $target=Join-Path $gameRoot $f
        try {
            if($had[$f]){
                $kept=Join-Path $previous $f
                # A file that could not be replaced is still the old one; leave it.
                if(!(Test-Path -LiteralPath $target) -or (Get-FileHash -LiteralPath $target -Algorithm SHA256).Hash -ne (Get-FileHash -LiteralPath $kept -Algorithm SHA256).Hash){Copy-Item -LiteralPath $kept -Destination $target -Force}
            } elseif(Test-Path -LiteralPath $target){Remove-Item -LiteralPath $target -Force}
        } catch {$notRestored+=$f}
    }
    if($notRestored.Count){throw "Installation failed: $reason These files could not be put back: $($notRestored -join ', '). Your previous files are in $previous. Close anything using the game's files and run this again."}
    if(Test-Path -LiteralPath $previous){Remove-Item -LiteralPath $previous -Recurse -Force -ErrorAction SilentlyContinue}
    throw "Installation failed: $reason Your previous files were put back. Close anything using the game's files and run this again."
}
if(Test-Path -LiteralPath $previous){Remove-Item -LiteralPath $previous -Recurse -Force -ErrorAction SilentlyContinue}
try {
foreach($key in $changes.Keys){New-ItemProperty -LiteralPath $regPath -Name $key -Value $changes[$key] -PropertyType DWord -Force|Out-Null}

# First install only: put the tested configuration in place, so the mod is
# actually the tested experience out of the box rather than compiled defaults
# (which leave the hands, the comfort options and the motion-sickness fixes all
# off). An existing DeusExHRVR.ini is somebody's own setup and is never read,
# written or backed up here - upgrades keep it untouched.
$iniTarget=Join-Path $gameRoot 'DeusExHRVR.ini'
$iniSource=Join-Path $PSScriptRoot 'DeusExHRVR.ini.comfort'
if(Test-Path -LiteralPath $iniTarget){
    $iniNote='Kept your existing DeusExHRVR.ini.'
}elseif(Test-Path -LiteralPath $iniSource){
    # No BOM: the mod reads this with GetPrivateProfile*, which silently ignores
    # the whole [VR] section if the file starts with one.
    [IO.File]::WriteAllText($iniTarget,[IO.File]::ReadAllText($iniSource),(New-Object Text.UTF8Encoding $false))
    $iniNote='Wrote the tested configuration to DeusExHRVR.ini. Snap turn is on; see the comments in that file to use smooth turning instead.'
}else{
    $iniNote='DeusExHRVR.ini.comfort not found; no configuration was written and the mod will run on its defaults.'
}
} catch {
    throw "The mod's files are installed, but setting the game's graphics options or writing DeusExHRVR.ini failed: $($_.Exception.Message) Run this again; it is safe to repeat. Your original files and settings are in $backupRoot."
}

'Installed native stereo bridge. Original files/settings are in '+$backupRoot
$iniNote
