param([Parameter(Mandatory=$true)][string]$GameDirectory)
$ErrorActionPreference='Stop'
# Require the matching entry point. Never accidentally invoke an old installer.
$scriptPath=Join-Path $PSScriptRoot 'install.ps1'
if(!(Get-Command -Name $scriptPath -CommandType ExternalScript).Parameters.ContainsKey('Uninstall')){
    throw 'Use install.ps1 and uninstall.ps1 from the same release folder.'
}
& $scriptPath -GameDirectory $GameDirectory -Uninstall
