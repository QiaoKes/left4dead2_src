#requires -Version 7.0
# Copy only missing official map files into an already prepared isolated release.
[CmdletBinding(SupportsShouldProcess)]
param([Parameter(Mandatory)][string]$MapSource)
$ErrorActionPreference='Stop'
$source=(Resolve-Path -LiteralPath $MapSource).ProviderPath
$root=[IO.Path]::GetFullPath("$PSScriptRoot/..")
$stage=[IO.Path]::GetFullPath("$root/build/profiles/dev/windows/x64/release/game")
if (!(Test-Path -LiteralPath "$stage/left4dead2/gameinfo.txt") -or
    !(Test-Path -LiteralPath "$source/left4dead2/gameinfo.txt") -or $source -eq $stage) {
    throw 'Supply an original game directory and prepare a separate release first.'
}
if (Get-Process left4dead2 -ErrorAction SilentlyContinue) { throw 'Close the client before staging maps.' }
$maps=(node "$PSScriptRoot/campaign-visual.cjs" campaigns | ConvertFrom-Json) | ForEach-Object { $_ }
if ($LASTEXITCODE -or $maps.Count -ne 57) { throw 'Invalid campaign manifest.' }
$copied=0
foreach ($folder in 'update','left4dead2_dlc3','left4dead2_dlc2','left4dead2_dlc1','left4dead2') {
    $target=[IO.Path]::GetFullPath("$stage/$folder/maps")
    for ($p=$target; $p -ne $root; $p=[IO.Path]::GetDirectoryName($p)) {
        if (!$p.StartsWith("$root\",[StringComparison]::OrdinalIgnoreCase) -or
            ((Test-Path -LiteralPath $p) -and ([IO.File]::GetAttributes($p) -band [IO.FileAttributes]::ReparsePoint))) {
            throw "Unsafe staging path $p"
        }
    }
    if (!(Test-Path -LiteralPath "$source/$folder/maps")) { continue }
    foreach ($file in Get-ChildItem -LiteralPath "$source/$folder/maps" -File) {
        if ($file.Name -notmatch '^(.+?)(?:\.bsp|\.nav|_l_\d+\.lmp|_exclude\.lst)$' -or $Matches[1] -notin $maps) { continue }
        $dest=Join-Path $target $file.Name
        if (Test-Path -LiteralPath $dest) {
            if (([IO.File]::GetAttributes($dest) -band [IO.FileAttributes]::ReparsePoint) -or
                (Get-FileHash -LiteralPath $dest).Hash -ne (Get-FileHash -LiteralPath $file.FullName).Hash) {
                throw "Existing map differs, preserved $dest"
            }
            continue
        }
        if ($PSCmdlet.ShouldProcess($dest,'Copy missing map file')) {
            [void][IO.Directory]::CreateDirectory($target)
            [IO.File]::Copy($file.FullName,$dest,$false)
            $copied++
        }
    }
}
Write-Output "$copied files copied"
