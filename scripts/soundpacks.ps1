# Release resources are pinned independently of the engine revision.
function Get-SoundPackPin {
    $pin = Get-Content "$PSScriptRoot/../.github/soundpacks.json" -Raw | ConvertFrom-Json
    if ($pin.tag -cnotmatch '\Aassets-v[1-9][0-9]*\z' -or
        $pin.file -cne ($pin.tag.Replace('assets-', 'soundpacks-') + '.zip') -or
        $pin.sha256 -cnotmatch '\A[0-9a-f]{64}\z' -or $pin.packs -lt 1 -or $pin.files -lt $pin.packs) {
        throw 'Invalid sound pack pin'
    }
    return $pin
}

function Assert-SoundPackHash($Path, $Pin) {
    if ((Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash -ne $Pin.sha256) {
        throw "Sound pack SHA-256 mismatch: $Path"
    }
}

function Get-ReleaseSoundPacks([string]$Directory) {
    $pin = Get-SoundPackPin
    $path = Join-Path $Directory $pin.file
    if (!(Test-Path -LiteralPath $path)) {
        if (!$env:GH_TOKEN -or !$env:GITHUB_REPOSITORY) { throw 'Authenticated GitHub download required' }
        [void][IO.Directory]::CreateDirectory($Directory)
        $tmp = "$path.$([guid]::NewGuid()).part"
        try {
            for ($attempt=1; $attempt -le 3; $attempt++) {
                [IO.File]::Delete($tmp)
                gh release download $pin.tag --repo $env:GITHUB_REPOSITORY --pattern $pin.file --output $tmp
                if (!$LASTEXITCODE) { break }
                if ($attempt -eq 3) { throw "Cannot download $($pin.tag)/$($pin.file)" }
                Start-Sleep -Seconds (2 * $attempt)
            }
            Assert-SoundPackHash $tmp $pin
            [IO.File]::Move($tmp, $path)
        } finally { [IO.File]::Delete($tmp) }
    }
    Assert-SoundPackHash $path $pin
    Write-Host "Verified $($pin.tag)/$($pin.file) $($pin.sha256)"
}

# Stream validated entries straight into the new ZIP. Never unpack into a game directory.
function Add-ReleaseSoundPacks($Archive, [string]$Path) {
    $pin = Get-SoundPackPin
    Assert-SoundPackHash $Path $pin
    $audio = [IO.Compression.ZipFile]::OpenRead($Path)
    try {
        if ($audio.Entries.Count -ne $pin.files) { throw 'Unexpected sound pack file count' }
        $seen = @{}
        $packs = @{}
        foreach ($entry in $audio.Entries) {
            $name = $entry.FullName
            Assert-RuntimeSoundPackPath $name
            if ($entry.Length -lt 1 -or $entry.Length -gt 1MB) { throw "Invalid size: $name" }
            $seen.Add($name, $true)
            $dir = $name.Substring(0, $name.LastIndexOf('/'))
            $packs[$dir] = $true
        }
        if ($packs.Count -ne $pin.packs) { throw 'Unexpected sound pack count' }
        foreach ($dir in $packs.Keys) {
            if (!$seen["$dir/hit1.wav"] -or !$seen["$dir/name.txt"]) { throw "Incomplete sound pack: $dir" }
        }
        foreach ($entry in $audio.Entries) {
            $source = $entry.Open()
            try { $hash = (Get-FileHash -InputStream $source -Algorithm SHA256).Hash }
            finally { $source.Dispose() }
            $target = $Archive.CreateEntry($entry.FullName, 'Fastest')
            $target.LastWriteTime = $entry.LastWriteTime
            $output = $target.Open()
            try {
                $source = $entry.Open()
                try { $source.CopyTo($output) } finally { $source.Dispose() }
            } finally { $output.Dispose() }
            [pscustomobject]@{path=$entry.FullName; bytes=$entry.Length; sha256=$hash.ToLowerInvariant()}
        }
    } finally { $audio.Dispose() }
}
