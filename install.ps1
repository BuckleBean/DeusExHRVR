param(
    [Parameter(Mandatory=$true)][string]$GameDirectory,
    [switch]$Uninstall
)
# Both public entry points use the same checks and recovery path. Removal needs no dist folder.
$ErrorActionPreference='Stop'
$gameRoot=(Resolve-Path -LiteralPath $GameDirectory).ProviderPath
$backupRoot=Join-Path $gameRoot 'DeusExHRVR-backup'
$manifestPath=Join-Path $backupRoot 'install.json'
$regPath='HKCU:\Software\Eidos\Deus Ex: HRDC\Graphics'
$changes=@{EnableDirectX11=1;StereoMode=1;EnableVSync=0;AntiAliasingMode=0}
$core=@('d3d11.dll','atidxx32.dll','atiadlxy.dll','DeusExHRVR\DeusExHRVRHost.exe')
$payload=Join-Path $PSScriptRoot 'dist'
$iniTarget=Join-Path $gameRoot 'DeusExHRVR.ini'
$iniSource=Join-Path $PSScriptRoot 'DeusExHRVR.ini.comfort'

function Assert-GameClosed {
    if(Get-Process DXHRDC -ErrorAction SilentlyContinue){throw 'Close Deus Ex first.'}
    if(Get-Process DeusExHRVRHost -ErrorAction SilentlyContinue){throw 'Close the VR companion first.'}
}

function Get-ContentHash($path) {
    try {$hash=(Get-FileHash -LiteralPath $path -Algorithm SHA256 -ErrorAction Stop).Hash}
    catch {throw "Could not read $path. $($_.Exception.Message)"}
    if(!$hash){throw "Could not read $path"}
    return $hash
}

function Get-TemporaryPath($path) {
    return "$path.$([guid]::NewGuid().ToString('N')).tmp"
}

# Only replace complete, verified files. Never truncate a live file to start a write.
function Publish-File($temp,$target) {
    if([IO.File]::Exists($target)){[IO.File]::Replace($temp,$target,[NullString]::Value)}
    else{[IO.File]::Move($temp,$target)}
}

function Write-CompleteText($path,$text) {
    Set-Content -LiteralPath $path -Value $text -Encoding UTF8
}

function Copy-VerifiedFile($source,$target,$expected) {
    [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($target))
    $temp=Get-TemporaryPath $target
    try {
        [IO.File]::Copy($source,$temp)
        if((Get-ContentHash $temp) -ne $expected){throw "Copy verification failed for $source"}
        Publish-File $temp $target
        if((Get-ContentHash $target) -ne $expected){throw "Verification failed for $target"}
    } finally {
        if([IO.File]::Exists($temp)){Remove-Item -LiteralPath $temp -Force -ErrorAction SilentlyContinue}
    }
}

function Get-GraphicsSnapshot {
    $reg=Get-Item -LiteralPath $regPath
    foreach($key in $changes.Keys){
        $exists=$reg.GetValueNames() -contains $key
        $value=if($exists){$reg.GetValue($key)}
        if($exists -and $value -isnot [int]){throw "Unexpected graphics value for $key. No changes made."}
        [pscustomobject]@{name=$key;existed=$exists;value=$value}
    }
}

function Set-GraphicsValue($setting) {
    if($setting.existed){
        New-ItemProperty -LiteralPath $regPath -Name $setting.name -Value $setting.value -PropertyType DWord -Force | Out-Null
    } elseif((Get-Item -LiteralPath $regPath).GetValueNames() -contains $setting.name){
        Remove-ItemProperty -LiteralPath $regPath -Name $setting.name
    }
}

function Save-Original($relative,$folder) {
    $source=Join-Path $gameRoot $relative
    $exists=Test-Path -LiteralPath $source
    $hash=$null
    if($exists){
        $hash=Get-ContentHash $source
        Copy-VerifiedFile $source (Join-Path $folder $relative) $hash
    }
    return [pscustomobject]@{path=$relative;existed=$exists;sha256=$hash}
}

# Validate the entire restore plan before the first target changes, including files
# no longer in today's payload. The first four names and four settings date back to v1.
function Read-Backup {
    try {
        $record=Get-Content -LiteralPath $manifestPath -Raw -Encoding UTF8 | ConvertFrom-Json
        if(!$record -or $record -is [array]){throw 'Empty backup'}
    } catch {
        throw "Cannot read install.json. Keep $backupRoot intact. Recover the complete record for this installation before retrying."
    }
    if($record.gameRoot -isnot [string] -or $record.gameRoot -ne $gameRoot -or
       $record.version -notin 1,2 -or $record.files -isnot [array] -or $record.settings -isnot [array]){
        throw 'Wrong game directory or unsupported install.json format.'
    }
    $seen=@{}
    foreach($entry in $record.files){
        $name=$entry.path
        if($name -isnot [string] -or $entry.existed -isnot [bool] -or $seen.ContainsKey($name) -or
            ($name -notin $core -and $name -ne 'DeusExHRVR\shaders\dxhr\table.csv' -and
             $name -notmatch '\ADeusExHRVR\\shaders\\dxhr\\compiled\\[A-Za-z0-9_. -]+\.cso\z')){
            throw 'Invalid or duplicate file in the backup record.'
        }
        $seen[$name]=$true
        if($entry.existed){
            $hash=Get-ContentHash (Join-Path $backupRoot $name)
            if($record.version -eq 1){
                # Old backups have no checksum. We can verify readability now and
                # protect against later damage, not prove their historical contents.
                Add-Member -InputObject $entry -NotePropertyName sha256 -NotePropertyValue $hash
            } elseif($entry.sha256 -isnot [string] -or $hash -ne $entry.sha256){
                throw "Original backup damaged: $name. Keep the backup folder and recover the original before retrying."
            }
        }
    }
    foreach($name in $core){if(!$seen[$name]){throw "Missing backup entry for $name"}}
    $seen=@{}
    foreach($s in $record.settings){
        if($s.name -isnot [string] -or !$changes.ContainsKey($s.name) -or $seen.ContainsKey($s.name) -or
           $s.existed -isnot [bool] -or ($s.existed -and $s.value -isnot [int] -and $s.value -isnot [long])){
            throw 'Invalid or duplicate graphics setting in the backup record.'
        }
        $seen[$s.name]=$true
    }
    if($seen.Count -ne $changes.Count){throw 'Incomplete graphics backup.'}
    return $record
}

function Test-OriginalFile($entry) {
    $path=Join-Path $gameRoot $entry.path
    if(!(Test-Path -LiteralPath $path)){return !$entry.existed}
    return $entry.existed -and (Get-ContentHash $path) -eq $entry.sha256
}

function Get-PayloadFiles {
    $files=$core
    $shaderRoot=Join-Path $payload 'DeusExHRVR\shaders\dxhr'
    if(Test-Path -LiteralPath (Join-Path $shaderRoot 'table.csv')){
        $files+='DeusExHRVR\shaders\dxhr\table.csv'
        foreach($shader in Get-ChildItem -LiteralPath (Join-Path $shaderRoot 'compiled') -Filter '*.cso' -File){
            if($shader.Name -notmatch '\A[A-Za-z0-9_. -]+\.cso\z'){throw 'Unexpected shader filename.'}
            $files+='DeusExHRVR\shaders\dxhr\compiled\'+$shader.Name
        }
    }
    foreach($name in $files){
        $path=Join-Path $payload $name
        if(![IO.File]::Exists($path)){throw "Missing payload: $name"}
        [pscustomobject]@{path=$name;existed=$true;sha256=(Get-ContentHash $path)}
    }
}

function Set-GameFile($entry,$from) {
    $target=Join-Path $gameRoot $entry.path
    try {
        if($entry.existed){
            Copy-VerifiedFile (Join-Path $from $entry.path) $target $entry.sha256
        } elseif([IO.File]::Exists($target)){
            [IO.File]::Delete($target)
        }
    } catch {throw "Could not update $target. $($_.Exception.Message)"}
}

function Remove-ScratchFolder($path) {
    if([IO.Path]::GetDirectoryName($path) -ne $gameRoot.TrimEnd('\') -or
       [IO.Path]::GetFileName($path) -notmatch '^DeusExHRVR-(previous|pending)-[0-9a-f]{32}$'){throw 'Unexpected temporary folder.'}
    if([IO.Directory]::Exists($path)){Remove-Item -LiteralPath $path -Recurse -Force -ErrorAction SilentlyContinue}
}

function Invoke-FileChange {
    $record=$null
    if([IO.Directory]::Exists($backupRoot) -and ([IO.File]::GetAttributes($backupRoot) -band [IO.FileAttributes]::ReparsePoint)){
        throw 'The backup folder must be a real folder inside this game directory.'
    }
    if(Test-Path -LiteralPath $manifestPath){$record=Read-Backup}
    if($Uninstall -and !$record){throw 'No active installation backup found.'}
    if(!(Test-Path -LiteralPath $regPath)){throw "Game graphics settings not found. Check the Windows account used to play the game."}
    $graphics=@(Get-GraphicsSnapshot)
    if($Uninstall){
        $plan=$record.files
        $from=$backupRoot
        $settings=$record.settings
    } else {
        $plan=@(Get-PayloadFiles)
        $from=$payload
        $settings=foreach($key in $changes.Keys){[pscustomobject]@{name=$key;existed=$true;value=$changes[$key]}}
        $iniNote='Kept your existing DeusExHRVR.ini.'
        $writeProfile=!(Test-Path -LiteralPath $iniTarget)
        if($writeProfile){
            $iniText=[IO.File]::ReadAllText($iniSource)
            $iniNote='Wrote the tested configuration to DeusExHRVR.ini. Snap turn is on.'
        }
    }

    $id=[guid]::NewGuid().ToString('N')
    $previous=Join-Path $gameRoot "DeusExHRVR-previous-$id"
    $pending=Join-Path $gameRoot "DeusExHRVR-pending-$id"
    $keepPrevious=$false
    $touched=@()
    $graphicsStarted=$false
    $before=@{}
    try {
        # Take an independent snapshot of the outgoing set for either direction.
        [void][IO.Directory]::CreateDirectory($previous)
        foreach($item in $plan){$before[$item.path]=Save-Original $item.path $previous}
        Write-CompleteText (Join-Path $previous 'graphics.json') (ConvertTo-Json -InputObject $graphics)
        Assert-GameClosed
        if(!$record){
            [void][IO.Directory]::CreateDirectory($pending)
            $entries=foreach($item in $plan){Save-Original $item.path $pending}
            $record=[ordered]@{version=2;gameRoot=$gameRoot;files=@($entries);settings=$graphics}
            Write-CompleteText (Join-Path $pending 'install.json') ($record | ConvertTo-Json -Depth 5)
            [IO.Directory]::Move($pending,$backupRoot)
        } elseif(!$Uninstall){
            foreach($item in $plan){
                if($item.path -in @($record.files.path)){continue}
                $record.files+=Save-Original $item.path $backupRoot
            }
            $record.version=2
            Write-CompleteText $manifestPath ($record | ConvertTo-Json -Depth 5)
        }
        foreach($item in $plan){
            if(!(Test-OriginalFile $before[$item.path])){throw "File changed during backup: $($item.path)"}
            $touched+=$item.path
            Set-GameFile $item $from
        }
        $graphicsStarted=$true
        foreach($s in $settings){Set-GraphicsValue $s}
        if(!$Uninstall -and $writeProfile){[IO.File]::WriteAllText($iniTarget,$iniText,[Text.UTF8Encoding]::new($false))}
    } catch {
        $reason=$_.Exception.Message
        $failed=@()
        foreach($name in $touched){
            try {
                if(!(Test-OriginalFile $before[$name])){Set-GameFile $before[$name] $previous}
            } catch {$failed+=$name}
        }
        if($graphicsStarted){
            foreach($s in $graphics){
                try {Set-GraphicsValue $s} catch {$failed+=$s.name}
            }
        }
        if($failed.Count){
            $keepPrevious=$true
            throw "Change failed: $reason Recovery needs attention for $($failed -join ', '). Keep $previous and $backupRoot."
        }
        throw "Change failed: $reason Game files and graphics settings were left as they were before this run."
    } finally {
        if(!$keepPrevious){Remove-ScratchFolder $previous}
        Remove-ScratchFolder $pending
    }
    if($Uninstall){
        'Restored original graphics settings and files. Your profile, calibration, logs and backup folder were kept.'
    } else {
        "Installed native stereo bridge. Original files and settings are in $backupRoot"
        $iniNote
    }
}

Assert-GameClosed
if(!$Uninstall){
    $exe=Join-Path $gameRoot 'DXHRDC.exe'
    if(!(Test-Path -LiteralPath $exe)){throw 'DXHRDC.exe not found.'}
    if((Get-ContentHash $exe) -ne '8266B6B4A5BF25F2F4E8DE068AA3720F6289C962BB1C2BB70A7B1C111BA510A1'){
        throw 'This build is staged for the inspected Steam DXHRDC 2.0.66.0 executable only.'
    }
}
# Keep simultaneous operations out of the gap between checks and publication.
$lockPath=Join-Path $gameRoot 'DeusExHRVR-install.lock'
$lock=[IO.FileStream]::new($lockPath,[IO.FileMode]::CreateNew,[IO.FileAccess]::Write,[IO.FileShare]::None,1,[IO.FileOptions]::DeleteOnClose)
try {Invoke-FileChange} finally {$lock.Dispose()}
