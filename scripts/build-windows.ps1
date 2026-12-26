param(
    [Parameter(Mandatory=$true)][string]$QtDir,
    [Parameter(Mandatory=$true)][string]$MinGW,
    [Parameter(Mandatory=$true)][string]$Core
)
$ErrorActionPreference = 'Stop'
Set-Location (Split-Path $PSScriptRoot -Parent)
$env:QTDIR = (Resolve-Path $QtDir).Path
$env:Path = "$MinGW\bin;$env:QTDIR\bin;$env:Path"
$env:CXX_x86_64_pc_windows_gnu = 'g++'
$env:CARGO_TARGET_X86_64_PC_WINDOWS_GNU_LINKER = 'gcc'
$target = 'x86_64-pc-windows-gnu'
cargo +stable-x86_64-pc-windows-gnu build --target $target --locked --release
if ($LASTEXITCODE) {throw 'cargo build failed'}
$targetDir = if ($env:CARGO_TARGET_DIR) {$env:CARGO_TARGET_DIR} else {'target'}
$stage = Join-Path $targetDir 'CyberNet'
if(Test-Path $stage){throw "Use a fresh CARGO_TARGET_DIR for packaging"}
New-Item -ItemType Directory -Force $stage | Out-Null
Copy-Item "$targetDir\$target\release\cybernet.exe" "$stage\CyberNet.exe"
Copy-Item $Core "$stage\sing-box.exe"
foreach ($dll in @('Qt6Core','Qt6Gui','Qt6Widgets','Qt6Svg')) {
    Copy-Item "$env:QTDIR\bin\$dll.dll" $stage
}
foreach ($dll in @('libstdc++-6','libwinpthread-1','libgcc_s_seh-1')) {
    Copy-Item "$MinGW\bin\$dll.dll" $stage
}
foreach ($item in @('platforms\qwindows.dll','imageformats\qsvg.dll','imageformats\qjpeg.dll')) {
    $sub = Split-Path $item -Parent
    New-Item -ItemType Directory -Force "$stage\$sub" | Out-Null
    Copy-Item "$env:QTDIR\plugins\$item" "$stage\$item"
}
Copy-Item LICENSE $stage
Copy-Item 'packaging\windows\licenses' $stage -Recurse -Force
Copy-Item 'docs\DEPENDENCIES.md' "$stage\licenses"
$out=Join-Path (Resolve-Path $targetDir).Path 'CyberNet.exe'
$payload=(Resolve-Path $stage).Path
makensis.exe "/DSTAGE=$payload" "/DOUTPUT=$out" packaging\windows\setup.nsi
if ($LASTEXITCODE) {throw 'NSIS failed'}
Get-FileHash $out
