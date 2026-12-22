# Run from the repository with Windows PowerShell 5.1 or PowerShell 7.
# -Before expects the public installer failures in the v0.9.2 scripts.
# -BeforeReview runs the additional review cases against the first Phase 1 fixes.
param([switch]$Before,[switch]$BeforeReview)
$ErrorActionPreference='Stop'
if($Before -and $BeforeReview){throw 'Choose one baseline at a time.'}
$root=Split-Path $PSScriptRoot
$lab=Join-Path $root ('build-fixture-'+[guid]::NewGuid().ToString('N').Substring(0,10))
$dummyHash='8266B6B4A5BF25F2F4E8DE068AA3720F6289C962BB1C2BB70A7B1C111BA510A1'
$files=@('d3d11.dll','atidxx32.dll','atiadlxy.dll','DeusExHRVR\DeusExHRVRHost.exe')
$ctx=@{}
$fakeKey=Join-Path $lab 'fake-graphics'
$regLiteral='HKCU:\Software\Eidos\Deus Ex: HRDC\Graphics'
$package=Join-Path $lab 'package'
$legacy=Join-Path $lab 'legacy'
function Assert-True($ok,$message){if(!$ok){throw $message}}
function Write-Fixture($path,$value){
    [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($path))
    [IO.File]::WriteAllText($path,$value,[Text.UTF8Encoding]::new($false))
}
function Get-FixtureHash($path){(Microsoft.PowerShell.Utility\Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash}
function Get-Process($Name){if($ctx.running -and $ctx.running -in $Name){return $ctx.running}}
function Get-Item($LiteralPath){
    if($LiteralPath -ne $fakeKey){throw "Unexpected key: $LiteralPath"}
    $item=[pscustomobject]@{}
    Add-Member -InputObject $item -MemberType ScriptMethod -Name GetValueNames -Value {return @($ctx.graphics.Keys)}
    Add-Member -InputObject $item -MemberType ScriptMethod -Name GetValue -Value {param($k) return $ctx.graphics[$k]}
    return $item
}
function New-ItemProperty($LiteralPath,$Name,$Value,$PropertyType,[switch]$Force){
    if($LiteralPath -ne $fakeKey){throw 'Unexpected settings write'}
    if($ctx.failKey -eq $Name){$ctx.failKey=$null;throw "Injected settings failure: $Name"}
    Assert-True ($PropertyType -eq 'DWord') 'Expected a graphics DWORD'
    $ctx.graphics[$Name]=[int]$Value
}
function Remove-ItemProperty($LiteralPath,$Name){
    if($LiteralPath -ne $fakeKey){throw 'Unexpected settings removal'}
    $ctx.graphics.Remove($Name)
}
function New-FixturePackage($folder,$old){
    foreach($script in 'install.ps1','uninstall.ps1'){
        if($old -or $BeforeReview){
            $rev=if($old){'eb3d461'}else{'782b64a'}
            $source=(git --no-optional-locks -C $root show ($rev+':'+$script)) -join [Environment]::NewLine
            if($LASTEXITCODE){throw "Missing scripts at $rev"}
        }else{$source=[IO.File]::ReadAllText((Join-Path $root $script))}
        # Even a missing mock cannot route fixture settings to the Windows registry.
        $source=$source.Replace($regLiteral,$fakeKey.Replace("'","''")).Replace($dummyHash,(Get-FixtureHash $ctx.exe))
        if($source -match 'HKCU:|HKEY_CURRENT_USER'){throw 'Fixture registry isolation failed'}
        if($script -eq 'install.ps1'){
            # Simulate a short write at the actual destination. The old writer throws
            # after truncation. The staged writer must itself detect the short write.
            if($old){
                $source=$source.Replace('| Set-Content -LiteralPath $manifestPath -Encoding utf8','| Write-FixtureManifest')
                $source=$source.Replace('[IO.File]::WriteAllText($iniTarget,','Write-OldProfile $iniTarget (').Replace(',(New-Object Text.UTF8Encoding $false))',')')
            }else{
                $source=$source.Replace('$stream.Write($bytes,0,$bytes.Length)', '$stream.Write($bytes,0,(Get-FixtureLength $path $bytes.Length))')
            }
        }
        Write-Fixture (Join-Path $folder $script) $source
    }
    foreach($f in $files){Write-Fixture (Join-Path "$folder\dist" $f) "VR $f"}
    Copy-Item -LiteralPath (Join-Path $root 'DeusExHRVR.ini.comfort') -Destination $folder
}
function Get-FixtureLength($target,$length){
    if([IO.Path]::GetFileName($target) -eq $ctx.short){
        $ctx.injected=$true
        if($ctx.half){return [int]($length/2)}
        return 0
    }
    return $length
}
function Write-FixtureManifest {
    process {
        $take=Get-FixtureLength $manifestPath $_.Length
        Set-Content -LiteralPath $manifestPath -Encoding UTF8 -Value $_.Substring(0,$take)
        if($take -lt $_.Length){throw 'Injected interruption in install.json'}
    }
}
function Write-OldProfile($target,$text){
    $take=Get-FixtureLength $target $text.Length
    Write-Fixture $target $text.Substring(0,$take)
    if($take -lt $text.Length){throw 'Injected interruption in DeusExHRVR.ini'}
}
function Reset-Fixture {
    $ctx.Clear()
    $ctx.game=Join-Path $lab ([guid]::NewGuid().ToString('N').Substring(0,6))
    $ctx.exe=Join-Path $ctx.game 'DXHRDC.exe'
    $ctx.ini=Join-Path $ctx.game 'DeusExHRVR.ini'
    $ctx.backup=Join-Path $ctx.game 'DeusExHRVR-backup'
    $ctx.manifest=Join-Path $ctx.backup 'install.json'
    $ctx.graphics=@{EnableVSync=1;StereoMode=0}
    Write-Fixture $ctx.exe 'fixture'
    Write-Fixture $fakeKey 'simulated registry'
}
function Invoke-Fixture([switch]$Remove,[switch]$Old){
    $folder=if($Old){$legacy}else{$package}
    $command=if($Remove){'uninstall.ps1'}else{'install.ps1'}
    & (Join-Path $folder $command) -GameDirectory $ctx.game | Out-Null
}
function Assert-Refused([scriptblock]$action,$pattern){
    try {& $action} catch {
        if($_.Exception.Message -notmatch $pattern){throw}
        return
    }
    throw "Expected a refusal matching $pattern"
}
function Get-Snapshot {
    $data=foreach($file in Get-ChildItem -LiteralPath $ctx.game -Recurse -Force -File | Sort-Object FullName){
        $file.FullName+' '+(Get-FixtureHash $file.FullName)
    }
    return ($data -join '|')+' '+(($ctx.graphics.GetEnumerator() | Sort-Object Name | ForEach-Object {$_.Key+'='+$_.Value}) -join ',')
}
function Assert-Same($was){
    $now=Get-Snapshot
    if($now -cne $was){throw "Unexpected change in files or graphics settings. Before $was After $now"}
}
function Assert-Installed {
    foreach($f in $files){
        Assert-True ((Get-FixtureHash (Join-Path $ctx.game $f)) -eq (Get-FixtureHash (Join-Path "$package\dist" $f))) "Payload mismatch $f"
    }
    Assert-True ($ctx.graphics.Count -eq 4 -and $ctx.graphics.StereoMode -eq 1 -and $ctx.graphics.EnableVSync -eq 0) 'Graphics defaults'
}
function Test-InstallerLock {
    foreach($remove in $false,$true){
        Reset-Fixture
        if($remove){Invoke-Fixture}
        $lockFile=Join-Path $ctx.game 'DeusExHRVR-install.lock'
        Write-Fixture $lockFile 'existing lock'
        $was=Get-Snapshot
        if($BeforeReview){
            Assert-Refused {Invoke-Fixture -Remove:$remove} '\.ctor|already exists'
            Assert-Same $was
            "D remove=$remove raw constructor error"
            continue
        }
        $message='Wait.*restart.*rename.*DeusExHRVR-install\.lock'
        Assert-Refused {Invoke-Fixture -Remove:$remove} $message
        Assert-Same $was
        $busy=[IO.File]::Open($lockFile,'Open','ReadWrite','None')
        try {Assert-Refused {Invoke-Fixture -Remove:$remove} $message}finally {$busy.Dispose()}
        Assert-Same $was
        [IO.File]::Move($lockFile,"$lockFile.old")
        Invoke-Fixture -Remove:$remove
        if($remove){Assert-True (![IO.File]::Exists($ctx.manifest)) 'Removal retry blocked'}
        else{Assert-Installed}
        Assert-True (![IO.File]::Exists($lockFile)) 'New lock survived normal completion'
        "PASS D remove=$remove stale and busy locks preserved, guidance shown, retry succeeded"
    }
}
function Test-InterruptedBackup {
    foreach($partial in $false,$true){
        Reset-Fixture
        $proxy=Join-Path $ctx.game $files[0]
        Write-Fixture $proxy 'original before interrupted setup'
        [void][IO.Directory]::CreateDirectory($ctx.backup)
        if($partial){Write-Fixture (Join-Path $ctx.backup 'atidxx32.dll.partial') 'unfinished'}
        $was=Get-Snapshot
        Assert-Refused {Invoke-Fixture -Remove} 'No active installation backup'
        Assert-Same $was
        if($BeforeReview){
            Assert-Refused {Invoke-Fixture} 'Existing backup folder has no usable record'
            Assert-Same $was
            "B partial=$partial blocked by recordless folder"
            continue
        }
        Invoke-Fixture
        Assert-Installed
        $archives=@(Get-ChildItem -LiteralPath $ctx.game -Directory -Filter 'DeusExHRVR-backup-incomplete-*')
        Assert-True ($archives.Count -eq 1) 'Expected one archived folder'
        if($partial){
            $oldPart=Join-Path $archives[0].FullName 'atidxx32.dll.partial'
            Assert-True ([IO.File]::ReadAllText($oldPart) -eq 'unfinished') 'Partial backup lost'
        }
        Invoke-Fixture -Remove
        Assert-True ([IO.File]::ReadAllText($proxy) -eq 'original before interrupted setup') 'Did not restore original'
        Assert-True ($ctx.graphics.Count -eq 2 -and $ctx.graphics.EnableVSync -eq 1) 'Did not restore graphics'
        "PASS B partial=$partial archived recordless folder, installed and restored originals"
    }
    if(!$BeforeReview){
        Reset-Fixture
        Invoke-Fixture
        [IO.File]::Delete($ctx.manifest)
        $was=Get-Snapshot
        Assert-Refused {Invoke-Fixture} 'companion.*install.json'
        Assert-Same $was
        'PASS B missing record with an existing VR host refused without changes'
    }
}
function Test-Downgrade {
    foreach($directRemoval in $true,$false){
        Reset-Fixture
        Invoke-Fixture
        Invoke-Fixture -Remove
        $retired=Join-Path $ctx.backup 'restored.json'
        $retiredHash=Get-FixtureHash $retired
        $proxy=Join-Path $ctx.game $files[0]
        Write-Fixture $proxy 'new original before downgrade'
        $ctx.graphics.AntiAliasingMode=7
        Invoke-Fixture -Old
        $was=Get-Snapshot
        if($BeforeReview){
            Assert-Refused {Invoke-Fixture -Remove:$directRemoval} 'Both active and restored'
            Assert-Same $was
            "A directRemoval=$directRemoval blocked by two records"
            continue
        }
        if(!$directRemoval){
            Invoke-Fixture
            Assert-Installed
        }
        Invoke-Fixture -Remove
        Assert-True ([IO.File]::ReadAllText($proxy) -eq 'new original before downgrade') 'Restored the wrong generation of files'
        Assert-True ($ctx.graphics.AntiAliasingMode -eq 7) 'Restored obsolete graphics settings'
        $saved=@(Get-ChildItem -LiteralPath $ctx.backup -File -Filter 'restored-*.json')
        Assert-True ($saved.Count -eq 1 -and (Get-FixtureHash $saved[0].FullName) -eq $retiredHash) 'Earlier record lost'
        Assert-True ([IO.File]::Exists($retired) -and ![IO.File]::Exists($ctx.manifest)) 'Active record not retired'
        "PASS A directRemoval=$directRemoval restored downgrade originals and retained previous record"
    }
    if(!$BeforeReview){
        Reset-Fixture
        Invoke-Fixture
        Invoke-Fixture -Remove
        Write-Fixture $ctx.manifest '{"version":'
        $was=Get-Snapshot
        Assert-Refused {Invoke-Fixture} 'Cannot read install.json'
        Assert-Refused {Invoke-Fixture -Remove} 'Cannot read install.json'
        Assert-Same $was
        'PASS A damaged active record refused even with a valid retired record'
    }
}
try {
    Reset-Fixture
    New-FixturePackage $package $Before.IsPresent
    New-FixturePackage $legacy $true
    "PowerShell $($PSVersionTable.PSVersion), before=$Before beforeReview=$BeforeReview"
    if(!$Before){
        Test-Downgrade
        Test-InterruptedBackup
        Test-InstallerLock
    }
    if($BeforeReview){return}
    Reset-Fixture
    $was=Get-Snapshot
    foreach($process in 'DXHRDC','DeusExHRVRHost'){
        $ctx.running=$process
        $guidance=if($process -eq 'DXHRDC'){'close'}else{'Task Manager or restart the computer'}
        Assert-Refused {Invoke-Fixture} $guidance
        Assert-Refused {Invoke-Fixture -Remove} $guidance
        Assert-Same $was
    }
    $ctx.running=$null
    Write-Fixture $ctx.exe 'wrong'
    Assert-Refused {Invoke-Fixture} 'executable'
    Write-Fixture $ctx.exe 'fixture'
    [IO.File]::Delete($fakeKey)
    Assert-Refused {Invoke-Fixture} 'graphics settings.*start Deus Ex once without the mod, close it'
    Assert-Same $was
    'PASS C game and companion refusals, Task Manager guidance, executable guard and first-launch guidance'
    Reset-Fixture
    $proxy=Join-Path $ctx.game $files[0]
    Write-Fixture $proxy 'original proxy'
    Invoke-Fixture
    Assert-Installed
    Assert-True ((Get-FixtureHash $ctx.ini) -eq (Get-FixtureHash "$package\DeusExHRVR.ini.comfort")) 'Wrong first INI bytes'
    Assert-True ([IO.File]::ReadAllBytes($ctx.ini)[0] -eq 91) 'Profile BOM'
    Write-Fixture $ctx.ini "Custom settings with no standard header"
    $custom=Get-FixtureHash $ctx.ini
    $manifest=Get-FixtureHash $ctx.manifest
    Write-Fixture (Join-Path "$package\dist" $files[1]) 'new mod version'
    Invoke-Fixture
    Assert-Installed
    Assert-True ((Get-FixtureHash $ctx.manifest) -eq $manifest) 'Unchanged manifest content'
    Invoke-Fixture -Remove
    Assert-True ((Get-FixtureHash $ctx.ini) -eq $custom) 'Custom INI changed'
    Assert-True ([IO.File]::ReadAllText($proxy) -eq 'original proxy') 'Original proxy lost'
    Assert-True ($ctx.graphics.Count -eq 2 -and $ctx.graphics.EnableVSync -eq 1 -and $ctx.graphics.StereoMode -eq 0) 'Original graphics not restored'
    foreach($f in $files[1..3]){Assert-True (![IO.File]::Exists((Join-Path $ctx.game $f))) "Stray file $f"}
    'PASS fresh profile bytes, upgrade first snapshot, uninstall, custom INI and settings'
    foreach($oldRemoval in $false,$true){
        foreach($existing in $false,$true){
            Reset-Fixture
            $proxy=Join-Path $ctx.game $files[0]
            if($existing){Write-Fixture $proxy 'first proxy'}
            Invoke-Fixture -Old:$oldRemoval
            Invoke-Fixture -Remove -Old:$oldRemoval
            Write-Fixture $proxy 'other tool'
            $ctx.graphics.AntiAliasingMode=7
            if(!$Before){
                $was=Get-Snapshot
                Invoke-Fixture -Remove
                Assert-Same $was
            }
            Invoke-Fixture
            Assert-Installed
            $kept=Join-Path $ctx.backup $files[0]
            $saved=[IO.File]::Exists($kept) -and [IO.File]::ReadAllText($kept) -eq 'other tool'
            Invoke-Fixture -Remove
            $survived=[IO.File]::Exists($proxy) -and [IO.File]::ReadAllText($proxy) -eq 'other tool'
            $prefs=$ctx.graphics.AntiAliasingMode -eq 7
            Assert-True ($saved -eq !$Before -and $survived -eq !$Before -and $prefs -eq !$Before) 'SI-01 reinstall outcome'
            "SI-01 oldRemoval=$oldRemoval previousProxy=$existing savedAtReinstall=$saved restored=$survived preferences=$prefs"
        }
    }
    Reset-Fixture
    Write-Fixture (Join-Path $ctx.game $files[1]) 'first driver'
    Invoke-Fixture -Old
    Invoke-Fixture
    Invoke-Fixture -Remove
    Assert-True ([IO.File]::ReadAllText((Join-Path $ctx.game $files[1])) -eq 'first driver') 'Legacy upgrade lost the original'
    'PASS active v0.9.2 upgrade restores first driver'
    if(!$Before){
        Reset-Fixture
        Invoke-Fixture
        Invoke-Fixture -Old -Remove
        $proxy=Join-Path $ctx.game $files[0]
        Write-Fixture $proxy 'tool after mixed removal'
        Invoke-Fixture
        Invoke-Fixture -Remove
        Assert-True ([IO.File]::ReadAllText($proxy) -eq 'tool after mixed removal') 'Old uninstaller with new backup'
        Reset-Fixture
        Invoke-Fixture -Old
        [IO.File]::Delete((Join-Path $ctx.game $files[1]))
        $was=Get-Snapshot
        Assert-Refused {Invoke-Fixture} 'Incomplete legacy'
        Assert-Same $was
        Reset-Fixture
        Invoke-Fixture -Old
        $proxy=Join-Path $ctx.game $files[0]
        Write-Fixture $proxy 'unknown proxy'
        Invoke-Fixture
        $preserved=@(Get-ChildItem -LiteralPath $ctx.game -Directory -Filter 'DeusExHRVR-previous-*')
        Assert-True ($preserved.Count -eq 1 -and [IO.File]::ReadAllText((Join-Path $preserved[0].FullName $files[0])) -eq 'unknown proxy') 'Ambiguous legacy file lost'
        'PASS mixed versions, incomplete legacy refusal and ambiguous file retained'
    }
    foreach($damage in 'missing','locked','corrupt'){
        Reset-Fixture
        $second=Join-Path $ctx.game $files[1]
        $saved=Join-Path $ctx.backup $files[1]
        Write-Fixture $second 'original'
        Invoke-Fixture
        if($damage -eq 'missing'){[IO.File]::Delete($saved)}
        if($damage -eq 'corrupt'){Write-Fixture $saved 'damaged'}
        $was=Get-Snapshot
        if($damage -eq 'locked'){$handle=[IO.File]::Open($saved,'Open','Read','None')}
        try {
            if($Before -and $damage -eq 'corrupt'){Invoke-Fixture -Remove}
            else {Assert-Refused {Invoke-Fixture -Remove} 'atidxx32.dll|used by another process'}
        }finally {if($damage -eq 'locked'){$handle.Dispose()}}
        $unchanged=(Get-Snapshot) -ceq $was
        Assert-True ($unchanged -ne $Before.IsPresent) "SI-24 $damage"
        "SI-24 later backup $damage, all files and settings unchanged=$unchanged"
        Write-Fixture $saved 'original'
        Invoke-Fixture -Remove
        Assert-True ([IO.File]::ReadAllText($second) -eq 'original') 'Backup retry failed'
    }
    if(!$Before){
        Reset-Fixture
        Write-Fixture (Join-Path $ctx.game $files[1]) 'old driver'
        Invoke-Fixture -Old
        [IO.File]::Delete((Join-Path $ctx.backup $files[1]))
        $was=Get-Snapshot
        Assert-Refused {Invoke-Fixture -Remove} 'atidxx32.dll'
        Assert-Same $was
        Reset-Fixture
        Write-Fixture (Join-Path $ctx.game $files[1]) 'original'
        Invoke-Fixture
        $was=Get-Snapshot
        $handle=[IO.File]::Open((Join-Path $ctx.game $files[1]),'Open','Read','Read')
        try {Assert-Refused {Invoke-Fixture -Remove} 'before this run'} finally {$handle.Dispose()}
        Assert-Same $was
        $ctx.failKey='StereoMode'
        Assert-Refused {Invoke-Fixture -Remove} 'Injected settings'
        Assert-Same $was
        Invoke-Fixture -Remove
        Assert-True ([IO.File]::ReadAllText((Join-Path $ctx.game $files[1])) -eq 'original') 'Uninstall retry failed'
        'PASS legacy missing backup, locked later target, registry failure, rollback and retry'
        Reset-Fixture
        Invoke-Fixture
        $record=Get-Content -LiteralPath $ctx.manifest -Raw | ConvertFrom-Json
        $record.settings[-1].name='unexpected'
        Write-Fixture $ctx.manifest ($record | ConvertTo-Json -Depth 5)
        $was=Get-Snapshot
        Assert-Refused {Invoke-Fixture -Remove} 'graphics setting'
        Assert-Same $was
        Reset-Fixture
        $ctx.graphics.StereoMode=-1
        Invoke-Fixture
        $valid=[IO.File]::ReadAllText($ctx.manifest)
        $record=$valid | ConvertFrom-Json
        ($record.settings | Where-Object {$_.name -eq 'StereoMode'}).value=4294967296
        Write-Fixture $ctx.manifest ($record | ConvertTo-Json -Depth 5)
        $was=Get-Snapshot
        Assert-Refused {Invoke-Fixture -Remove} 'graphics setting'
        Assert-Same $was
        Write-Fixture $ctx.manifest $valid
        Invoke-Fixture -Remove
        Assert-True ($ctx.graphics.StereoMode -eq -1) 'Signed DWORD lost'
        'PASS reject oversized graphics value before changes and restore signed DWORD'
        Reset-Fixture
        Invoke-Fixture
        $target=Join-Path $ctx.game $files[3]
        $was=Get-Snapshot
        Write-Fixture (Join-Path "$package\dist" $files[1]) 'upgrade dll'
        Write-Fixture (Join-Path "$package\dist" $files[3]) 'upgrade host'
        $handle=[IO.File]::Open($target,'Open','Read','Read')
        try {Assert-Refused {Invoke-Fixture} 'DeusExHRVRHost.exe'}finally {$handle.Dispose()}
        Assert-Same $was
        Invoke-Fixture
        Assert-Installed
        'PASS invalid final setting refused before changes and interrupted upgrade recovered'
    }
    foreach($half in $false,$true){
        Reset-Fixture
        $ctx.short='DeusExHRVR.ini'
        $ctx.half=$half
        Assert-Refused {Invoke-Fixture} 'interruption|Incomplete write'
        $partial=[IO.File]::Exists($ctx.ini)
        Assert-True ($ctx.injected -and $partial -eq $Before.IsPresent) 'Unexpected interrupted profile'
        $ctx.short=$null
        Invoke-Fixture
        $complete=(Get-FixtureHash $ctx.ini) -eq (Get-FixtureHash "$package\DeusExHRVR.ini.comfort")
        Assert-True ($complete -ne $Before.IsPresent) 'SI-04 retry result'
        "SI-04 half=$half partialProfile=$partial completeAfterRetry=$complete"
    }
    foreach($custom in '','[VR]','custom without a VR section'){
        Reset-Fixture
        Write-Fixture $ctx.ini $custom
        $handle=[IO.File]::Open($ctx.ini,'Open','ReadWrite','None')
        try {Invoke-Fixture; Invoke-Fixture -Remove} finally {$handle.Dispose()}
        Assert-True ([IO.File]::ReadAllText($ctx.ini) -ceq $custom) 'Existing profile changed'
    }
    'PASS existing empty, short and custom INIs held exclusively through install and removal'
    foreach($half in $false,$true){
        foreach($first in $true,$false){
            Reset-Fixture
            $table=Join-Path $package 'dist\DeusExHRVR\shaders\dxhr\table.csv'
            $shader=Join-Path $package 'dist\DeusExHRVR\shaders\dxhr\compiled\demo.cso'
            if(!$first){
                Invoke-Fixture
                Write-Fixture $table 'shader table'
                Write-Fixture $shader 'compiled'
            }
            $was=Get-Snapshot
            $ctx.short='install.json'
            $ctx.half=$half
            Assert-Refused {Invoke-Fixture} 'interruption|Incomplete write'
            $unchanged=(Get-Snapshot) -ceq $was
            Assert-True ($ctx.injected -and $unchanged -ne $Before.IsPresent) 'SI-23 interruption'
            $ctx.short=$null
            if($Before){
                $readable=$false
                try {$parsed=Get-Content -LiteralPath $ctx.manifest -Raw | ConvertFrom-Json; $readable=[bool]$parsed.gameRoot} catch {}
                Assert-True (!$readable) 'Old record unexpectedly readable'
                Assert-Refused {Invoke-Fixture} 'JSON|backup|game directory|Invalid object|Unterminated|expected|Invalid array|string passed|Unrecognized'
                Assert-Refused {Invoke-Fixture -Remove} 'JSON|backup|game directory|Invalid object|Unterminated|expected|Invalid array|string passed|Unrecognized'
            }else{
                if(!$first){
                    Invoke-Fixture -Remove
                    Assert-True (![IO.File]::Exists((Join-Path $ctx.game $files[0]))) 'Previous manifest unusable'
                }else{Assert-Refused {Invoke-Fixture -Remove} 'No active'}
                Invoke-Fixture
                Assert-Installed
                Invoke-Fixture -Remove
            }
            "SI-23 first=$first half=$half originalRecordOrAbsencePreserved=$unchanged retryAndRestore=$(!$Before)"
            if(!$first){[IO.File]::Delete($shader);[IO.File]::Delete($table)}
        }
    }
    if(!$Before){
        Reset-Fixture
        Invoke-Fixture
        $h=[IO.File]::Open($ctx.manifest,'Open','Read','Read')
        try {
            Invoke-Fixture
            $was=Get-Snapshot
            Write-Fixture $table 'table'
            Write-Fixture $shader 'blob'
            Assert-Refused {Invoke-Fixture} 'before this run'
            Assert-Same $was
        }finally {$h.Dispose()}
        Invoke-Fixture
        Assert-True ([IO.File]::Exists((Join-Path $ctx.game 'DeusExHRVR\shaders\dxhr\compiled\demo.cso'))) 'Shader extension'
        Invoke-Fixture -Remove
        [IO.File]::Delete($shader);[IO.File]::Delete($table)
        foreach($invalid in '','{"version":'){
            Reset-Fixture
            Invoke-Fixture
            Write-Fixture $ctx.manifest $invalid
            $was=Get-Snapshot
            Assert-Refused {Invoke-Fixture} 'Cannot read install.json'
            Assert-Refused {Invoke-Fixture -Remove} 'Cannot read install.json'
            Assert-Same $was
        }
        'PASS no rewrite on unchanged upgrade, locked extension, shader retry, empty/truncated record refused'
    }
} finally {
    if([IO.Directory]::Exists($lab)){
        $absolute=(Resolve-Path -LiteralPath $lab).ProviderPath
        if([IO.Path]::GetDirectoryName($absolute) -ne $root -or [IO.Path]::GetFileName($absolute) -notmatch '^build-fixture-[0-9a-f]{10}$'){throw 'Unsafe fixture location'}
        Remove-Item -LiteralPath $absolute -Recurse -Force
    }
}
