param([ValidateSet("on","off")][string]$Mode="on")
$ErrorActionPreference='Stop'
$root=Join-Path $env:LOCALAPPDATA "Programs\CyberNet"
$exe=Join-Path $root 'CyberNet.exe'
$path=Join-Path ([Environment]::GetFolderPath('Startup')) 'CyberNet.lnk'
if($Mode -eq "off"){
    if(Test-Path -LiteralPath $path){Remove-Item -LiteralPath $path}
    exit
}
if(!(Test-Path -LiteralPath $exe)){throw "CyberNet.exe was not found in $root"}
$link=(New-Object -ComObject WScript.Shell).CreateShortcut($path)
$link.TargetPath=$exe
$link.WorkingDirectory=$root
$link.Save()
