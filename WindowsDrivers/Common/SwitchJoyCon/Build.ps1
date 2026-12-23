param([string]$OutDir = "$PSScriptRoot\build", [switch]$NoSign)
$ErrorActionPreference = 'Stop'
& "$PSScriptRoot\..\..\t214\Hoag\tools\Build-Driver.ps1" `
    -Name switchjoycon -Sources "$PSScriptRoot\switchjoycon.c" `
    -OutDir $OutDir -Inf "$PSScriptRoot\switchjoycon.inf" `
    -Libs vhfkm.lib,libcntpr.lib -NoSign:$NoSign
