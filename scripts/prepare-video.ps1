# Monthly LGPL shared x64 build. Keep the ABI names in scripts/runtime.lua in sync.
$ErrorActionPreference = 'Stop'
$root = Join-Path $PSScriptRoot '../src/lib/win64'
foreach ($dir in 'cache','licenses','bin','lib','include') {
    New-Item -ItemType Directory -Force -Path (Join-Path $root $dir) | Out-Null
}
$base = 'ffmpeg-n8.1.3-1018-g945159fc5b-win64-lgpl-shared-8.1'
$release = 'https://github.com/FFmpeg-Builds/FFmpeg-Builds/releases/download/autobuild-2026-11-30-12-45'
function Get-VerifiedVideoFile($url, $cache, $sha) {
    if ((Test-Path -LiteralPath $cache) -and (Get-FileHash -LiteralPath $cache).Hash -eq $sha) { return }
    $temp = "$cache.$([guid]::NewGuid()).part"
    try {
        Invoke-WebRequest -UseBasicParsing -Uri $url -OutFile $temp
        if ((Get-FileHash -LiteralPath $temp).Hash -ne $sha) { throw 'Unexpected FFmpeg SHA256' }
        Move-Item -LiteralPath $temp -Destination $cache -Force
    } finally {
        if (Test-Path -LiteralPath $temp) { Remove-Item -LiteralPath $temp }
    }
}
$cache = Join-Path $root 'cache/ffmpeg-945159fc5b.zip'
$gpl = Join-Path $root 'cache/ffmpeg-945159fc5b-GPLv3.txt'
Get-VerifiedVideoFile "$release/$base.zip" $cache 'EE25BBE9F737686B2184FF119CADA3F3DB3371E73D9A5839C63FEAEE84537D4E'
Get-VerifiedVideoFile 'https://raw.githubusercontent.com/FFmpeg/FFmpeg/945159fc5b/COPYING.GPLv3' $gpl '8CEB4B9EE5ADEDDE47B31E975C1D90C73AD27B6B165A1DCD80C7C545EB65B903'
Add-Type -AssemblyName System.IO.Compression.FileSystem
$zip = [IO.Compression.ZipFile]::OpenRead($cache)
try {
    foreach ($entry in $zip.Entries) {
        if (!$entry.FullName.StartsWith("$base/")) { continue }
        $relative = $entry.FullName.Substring($base.Length + 1)
        if ($relative -notmatch '^(bin/(avcodec-62|avformat-62|avutil-60|swscale-9|swresample-6)\.dll|include/lib(avcodec|avformat|avutil|swscale)/[\w.-]+\.h|lib/(avcodec|avformat|avutil|swscale)\.lib)$') { continue }
        $dest = Join-Path $root $relative
        [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($dest))
        [IO.Compression.ZipFileExtensions]::ExtractToFile($entry, $dest, $true)
    }
    $license = Join-Path $root 'licenses/FFmpeg-LGPL.txt'
    [IO.Compression.ZipFileExtensions]::ExtractToFile($zip.GetEntry("$base/LICENSE.txt"), $license, $true)
    Add-Content -LiteralPath $license -Encoding ASCII -Value @"

This software uses shared libraries from FFmpeg under the GNU LGPL v3.
Unmodified binary distribution: $release/$base.zip
FFmpeg upstream source: https://github.com/FFmpeg/FFmpeg/commit/945159fc5b
Build recipes and dependencies: https://github.com/FFmpeg-Builds/FFmpeg-Builds

$([IO.File]::ReadAllText($gpl))
"@
} finally { $zip.Dispose() }
