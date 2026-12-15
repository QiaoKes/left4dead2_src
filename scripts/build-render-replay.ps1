#requires -Version 7.0
[CmdletBinding()]
param([switch]$FetchHeaders)
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot
$sdk="$root/build/tools/renderdoc"
$bin="$sdk/RenderDoc_1.47_64"
$inc="$sdk/replay"
$out="$root/build/tools/render-replay"
if (!(Test-Path "$bin/renderdoc.dll")) { throw 'Install the x64 RenderDoc 1.47 SDK in build/tools/renderdoc/RenderDoc_1.47_64' }
New-Item -ItemType Directory -Force $out,$inc | Out-Null
foreach ($line in Get-Content "$PSScriptRoot/renderdoc-1.47.sha256") {
    $hash,$name=$line.Split(' ')
    if ($name -notmatch '^\w+\.h$') { throw 'Bad RenderDoc header manifest' }
    if ($FetchHeaders -and !(Test-Path "$inc/$name")) {
        Invoke-WebRequest "https://raw.githubusercontent.com/baldurk/renderdoc/v1.47/renderdoc/api/replay/$name" -OutFile "$inc/$name"
    }
    if ((Get-FileHash "$inc/$name").Hash -ne $hash) { throw "Header mismatch $name" }
}
$vs=& "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (!$vs) { throw 'MSVC required' }
Push-Location $out
try {
    Copy-Item "$bin/renderdoc.dll" . -Force
    $vars="call ""$vs\VC\Auxiliary\Build\vcvars64.bat"" >nul"
    $exports=cmd.exe /d /c "$vars && dumpbin /exports renderdoc.dll"
    if ($LASTEXITCODE) {throw 'dumpbin failed'}
    @('LIBRARY renderdoc','EXPORTS') + @($exports | ForEach-Object { if ($_ -match '^\s*\d+\s+\w+\s+\w+\s+(\S+)') {$Matches[1]} }) | Set-Content renderdoc.def -Encoding ascii
    cmd.exe /d /c "$vars && lib /nologo /def:renderdoc.def /machine:x64 /out:renderdoc.lib && cl /nologo /EHsc /O2 /std:c++17 /DRENDERDOC_PLATFORM_WIN32 /I""$inc"" ""$root/tests/renderlab/replay.cpp"" renderdoc.lib /Fe:replay.exe"
    if ($LASTEXITCODE) {throw 'Replay build failed'}
} finally { Pop-Location }
