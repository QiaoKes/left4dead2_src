# Shared by the disposable ZIP fixture and the pre-launch gate.
function Assert-RuntimeFiles($Root, $Files, $Sentinels) {
    foreach ($file in $Files) {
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
