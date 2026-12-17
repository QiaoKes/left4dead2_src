# Run only against a pre-staged isolated x64 package under build/perf.
param(
    [Parameter(Mandatory)][string]$GameRoot,
    [ValidateSet('Hud','Official','Direct')][string]$Mode = 'Hud',
    [ValidateRange(800,7680)][int]$Width = 2560,
    [ValidateRange(600,4320)][int]$Height = 1440
)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path -LiteralPath $GameRoot).Path
$perf = (Resolve-Path "$PSScriptRoot/../build/perf").Path + '\'
if (!$root.StartsWith($perf, [StringComparison]::OrdinalIgnoreCase)) { throw 'Use an isolated build/perf package.' }
if (Get-Process left4dead2_x64 -ErrorAction SilentlyContinue) { throw 'Client already running' }
$name = 'audit_' + [guid]::NewGuid().ToString('N').Substring(0,10)
$dir = Join-Path $root 'left4dead2'
$null = New-Item -ItemType Directory -Path "$dir/testscripts" -Force
$flags = if ($Mode -eq 'Official') { '-localbaseline' } else { '-testworkshop' }
$body = @"
echo BEGIN_$name
Test_Wait 1
Test_SendKey \r
Test_Wait 1
Test_MainMenuControls
Test_UILayout quickjoin_zero
Test_Wait 1
jpeg ${name}_menu 95
Test_Wait 1
"@
if ($Mode -eq 'Hud') {
    $body += "`n" + @"
Test_MenuAction FlmCampaignFlyout
Test_Wait 1
Test_MenuAction check
Test_MenuAction Addons
Test_Wait 2
Test_MenuAction check
jpeg ${name}_addons 95
Test_Wait 1
Test_Addons back
Test_Wait 1
Test_Addons open
Test_Wait 2
Test_Addons back
Test_Wait 1
Test_MenuAction Video
Test_Wait 1
Test_MenuAction check
"@
} else {
    $body += "`nTest_UILayout video`nTest_Wait 1"
}
$body += "`nTest_UILayout password`nTest_Wait 1`njpeg ${name}_pw 95`nTest_Wait 1"
if ($Mode -ne 'Direct') {
    $body += "`nTest_UILayout cancel`nTest_Wait 1`nTest_UILayout cancel`nTest_Wait 1`nTest_MainMenuControls"
}
$body + "`necho END_$name`nquit`n" | Set-Content "$dir/testscripts/$name.txt" -Encoding ascii
$cmd = "-multirun -insecure -windowed -w $Width -h $Height -nojoy -nobreakpad -background 1 -language schinese -condebug -novid -perfbackground -testscript $name.txt $flags +sv_lan 1"
$p = Start-Process -FilePath "$root/left4dead2_x64.exe" -WorkingDirectory $root -ArgumentList $cmd -PassThru -WindowStyle Hidden
if (!$p.WaitForExit(90000)) { $p.Kill(); $p.WaitForExit(); throw "Timeout $name" }
if ($p.ExitCode -ne 0) { throw "Exit $($p.ExitCode) $name" }
$log = Get-Content "$dir/console.log" -Raw
$begin = $log.LastIndexOf("BEGIN_$name")
if ($begin -lt 0) { throw "Missing test marker $name" }
$log = $log.Substring($begin)
$log | Set-Content "$root/$name.log"
$required = @("END_$name", "audit ${Width}x$Height buttons=\d+ bounds=0 overlap=0 text=0", 'menu controls=pass')
if ($Mode -eq 'Hud') {
    $required += 'layout=standalone actions=4','flyout=FlmCampaignFlyout','video=0 addons=1','video=1 addons=0','addon scan packages=\d+ hits=[1-9]'
}
if ($Mode -ne 'Direct') { $required += 'password callback=pass','password cancel=pass' }
foreach ($pattern in $required) {
    if ($log -notmatch $pattern) { throw "Missing $pattern in $name.log" }
}
if ($log -match 'menu controls=fail|password \w+=fail|audit .* (bounds|overlap|text)=[1-9]') { throw "UI failure in $name.log" }
"$Mode ${Width}x$Height passed ($name)"
