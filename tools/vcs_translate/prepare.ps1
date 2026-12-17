# Set up a standalone Xmake project under build/. Never part of the game build.
param([string]$Archive)

$ErrorActionPreference = 'Stop'
$commit = 'd4b40d87737d770fd62f256f9e718a65d223504f'
$sha256 = '5208F406F2863FEAD3E976D55FFBD8280D5213F960CDEC17C13C8496F913596A'
$out = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../build/vcs_translate'))
New-Item -ItemType Directory -Force $out | Out-Null

if (!$Archive) {
    $Archive = Join-Path $out "mojoshader-$commit.tar.gz"
    if (!(Test-Path -LiteralPath $Archive)) {
        Invoke-WebRequest "https://codeload.github.com/icculus/mojoshader/tar.gz/$commit" -OutFile $Archive
    }
}
if ((Get-FileHash -LiteralPath $Archive -Algorithm SHA256).Hash -ne $sha256) {
    throw "Unexpected MojoShader archive SHA256 at $Archive"
}
$dep = Join-Path $out 'mojoshader'
New-Item -ItemType Directory -Force $dep | Out-Null
tar.exe -xf $Archive --strip-components=1 -C $dep
if ($LASTEXITCODE -ne 0) { throw 'MojoShader extraction failed' }

# VS 2.0 aliases appear inside expressions. A trailing semicolon breaks FXC.
$profile = Join-Path $dep 'profiles/mojoshader_profile_hlsl.c'
$old = 'output_line(ctx, "#define %s %s[%d];", varname, name, index);'
$new = 'output_line(ctx, "#define %s %s[%d]", varname, name, index); /* Local fix: expression alias */'
$source = [IO.File]::ReadAllText($profile)
if (!$source.Contains($old)) { throw 'Unexpected MojoShader uniform alias' }
[IO.File]::WriteAllText($profile, $source.Replace($old, $new))
Set-Content -LiteralPath (Join-Path $out 'xmake.lua') -Encoding ascii -Value 'includes("../../tools/vcs_translate")'
