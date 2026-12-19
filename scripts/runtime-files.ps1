# Shared by the disposable ZIP fixture and the pre-launch gate.
function Get-RuntimeFixtureRoot([string]$OutputDirectory) {
    # Use numeric characters so Windows PowerShell 5.1 can read ASCII scripts.
    $localized = Join-Path $OutputDirectory (([string][char]0x6e38) + [char]0x620f + ' Game Root')
    $plain = Join-Path $OutputDirectory 'Game Root'
    $roots = @($localized,$plain | Where-Object { [IO.Directory]::Exists($_) })
    if ($roots.Count -ne 1) { throw 'Expected exactly one isolated game directory' }
    foreach ($path in $OutputDirectory,$roots[0]) {
        if ([IO.File]::GetAttributes($path) -band [IO.FileAttributes]::ReparsePoint) {
            throw "Linked installation directory: $path"
        }
    }
    return $roots[0]
}

function Assert-RuntimeSoundPackPath([string]$Relative) {
    if ($Relative -cnotmatch '\Aleft4dead2/sound/reborn/loud/HKS_[a-zA-Z0-9_]{1,92}/(name[.]txt|(hit[1-8]|headhit|kill|headkill|special|specialhead|boss)[.]wav)\z') {
        throw "Unexpected sound pack path: $Relative"
    }
}

function Assert-RuntimeDestination([string]$Relative) {
    if ($Relative -clike 'left4dead2/sound/reborn/loud/HKS_*') { Assert-RuntimeSoundPackPath $Relative; return }
    if ($Relative -cmatch '\Aleft4dead2/sound/reborn/loud/gvhbox/(name[.]txt|GVHBOX-MIT[.]txt|(hit[1-8]|headhit|headkill|special|specialhead)[.]wav)\z') { return }
    if ($Relative -ceq 'bin64/shaders/dx11_sm5.bin') { return }
    if ($Relative -ceq 'bin64/FFmpeg-LGPL.txt') { return }
    if ($Relative -cmatch '\Abin64/(avformat-62|avcodec-62|avutil-60|swscale-9|swresample-6)[.]dll\z') { return }
    if ($Relative -cnotmatch '\A(left4dead2_x64[.]exe|(?:left4dead2/)?bin64/[a-zA-Z0-9_]+[.]dll)\z') {
        throw "Unexpected runtime destination: $Relative"
    }
}

function Assert-RuntimeFiles($Root, $Files, $Sentinels) {
    foreach ($file in $Files) {
        Assert-RuntimeDestination $file.path
        $path = "$Root/$($file.path)"
        if (![IO.File]::Exists($path)) { throw "Missing installed file $($file.path)" }
        if ((Get-FileHash -LiteralPath $path).Hash -ne $file.sha256) { throw "Changed installed file $($file.path)" }
    }
    foreach ($item in $Sentinels.PSObject.Properties) {
        if ((Get-FileHash -LiteralPath "$Root/$($item.Name)").Hash -ne $item.Value) {
            throw "Changed fixture $($item.Name)"
        }
    }
}
