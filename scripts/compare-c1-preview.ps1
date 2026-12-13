#requires -Version 7.0
param(
    [Parameter(Mandatory)][ValidatePattern('^[a-z0-9][a-z0-9-]{0,39}$')][string]$Run,
    [Parameter(Mandatory)][ValidatePattern('^[a-f0-9]{10}$')][string]$Enhanced,
    [Parameter(Mandatory)][ValidatePattern('^[a-f0-9]{10}$')][string]$Stock
)
$ErrorActionPreference='Stop'
$out=[IO.Path]::GetFullPath("$PSScriptRoot/../build/perf/install-$Run")
. "$PSScriptRoot/runtime-files.ps1"
$null=Get-RuntimeFixtureRoot $out
$zip=(Get-FileHash "$out/runtime.zip").Hash
$groups="enhanced-c1_$Enhanced","stock-c1_$Stock"
$poses=@{}
$scenarios=foreach ($group in $groups) {
    $dir="$out/$group"
    $hashes=Import-Csv "$dir/hashes.csv"
    if ($hashes[0].Hash -ne $zip -or $hashes[-1].Hash -ne (Get-FileHash "$dir/scenario.txt").Hash) { throw "Hash mismatch $group" }
    if ((Get-Content "$dir/exit.txt") -ne '0') { throw "Bad exit $group" }
    $log=Get-Content "$dir/console.log"
    if (!($log -match '^C1_QUICK_END') -or ($group.StartsWith('stock') -eq [bool]($log -match '^PBR_PACK '))) { throw "Wrong variant $group" }
    $poses[$group]=@($log -match '^setpos .*;setang ')
    (Get-Content -Raw "$dir/scenario.txt") -replace 'jpeg c1_[0-9a-f]{10}_','jpeg '
}
if ($scenarios[0] -cne $scenarios[1]) { throw 'Camera scripts differ' }
$names=@{'1_0'='酒店 · 客房';'1_1'='酒店 · 内墙';'1_wood'='酒店 · 木墙与电梯';'1_robe'='酒店 · 挂袍与烟雾';
         '2_0'='街道 · 庭院地面';'2_1'='街道 · 室外';'3_0'='商场 · 地毯';'3_1'='商场 · 墙面近景';
         '3_hall'='商场 · 扶梯大厅';'4_0'='中庭 · 底层';'4_1'='中庭 · 俯视'}
$shots=[regex]::Matches($scenarios[0],'(?m)^jpeg c1_(\w+) ')
foreach ($group in $groups) {
    if ($poses[$group].Count -ne $shots.Count) { throw "Missing camera positions $group" }
}
$views=for ($i=0; $i -lt $shots.Count; ++$i) {
    $m=$shots[$i]
    $id=$m.Groups[1].Value
    if (!$names.ContainsKey($id)) { continue }
    $a=($poses[$groups[0]][$i] -replace '^setpos |;setang ', ' ').Trim().Split(' ')
    $b=($poses[$groups[1]][$i] -replace '^setpos |;setang ', ' ').Trim().Split(' ')
    if ($a.Count -ne 6 -or $b.Count -ne 6) { throw "Malformed pose $id" }
    foreach ($axis in 0..5) {
        $delta=[Math]::Abs([double]$a[$axis]-[double]$b[$axis])
        if (![double]::IsFinite($delta) -or $delta -gt 0.01) { throw "Camera mismatch $id" }
    }
    foreach ($group in $groups) { if (!(Get-Item "$out/$group/c1_$id.jpg").Length) { throw "Missing $id" } }
    "<option value='$id'>$($names[$id])</option>"
}
if (!$views) { throw 'No fixed cameras' }
@"
<!doctype html><html lang="zh-CN"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>C1 四图材质对照</title>
<style>
*{box-sizing:border-box}body{margin:0;background:#121615;color:#edf1e9;font:16px/1.55 system-ui,sans-serif}main{width:min(94%,1280px);margin:3vh auto}
header,footer{display:flex;align-items:center;justify-content:space-between;gap:12px;flex-wrap:wrap}h1{font-size:clamp(22px,3vw,36px);font-weight:600;margin:0}
p,footer{color:#b8c4bb;font-size:14px}select,button{font:inherit;padding:8px 14px;color:inherit;background:#202824;border:1px solid #56665e;border-radius:6px;cursor:pointer}
figure{margin:18px 0 8px;position:relative;aspect-ratio:16/9;background:#080909;--cut:50%}img{position:absolute;width:100%;inset:0}
#before{clip-path:inset(0 calc(100% - var(--cut)) 0 0)}b{position:absolute;top:12px;padding:4px 12px;background:#101612df;border-radius:4px;font-weight:500}
#bar{position:absolute;left:var(--cut);height:100%;border-left:2px solid #dcffa5}input{width:100%;accent-color:#c5ef88;cursor:ew-resize}nav{display:flex;gap:6px}
</style><main><header><h1>C1 四图材质对照</h1><nav><button id="prev" aria-label="上一张">←</button><select id="scene" aria-label="固定机位">$($views -join '')</select><button id="next" aria-label="下一张">→</button></nav></header>
<figure id="frame"><img id="after" alt="增强材质"><img id="before" alt="原版材质"><div id="bar"></div><b style="left:12px">原版材质</b><b style="right:12px">增强材质</b></figure>
<input id="split" type="range" value="50" aria-label="左右对照分界线"><footer><span>拖动滑块比较同机位画面。烟雾、角色、提示与曝光会随模拟变化。</span><span>DX11 · 档 3 · 1280 × 720 · 构建 $($zip.Substring(0,10))</span></footer>
<script>
const el=id=>document.getElementById(id), s=el('scene');
function show(){el('before').src='$($groups[1])/c1_'+s.value+'.jpg';el('after').src='$($groups[0])/c1_'+s.value+'.jpg'}
function step(d){s.selectedIndex=(s.selectedIndex+d+s.length)%s.length;show()}
el('next').onclick=()=>step(1);el('prev').onclick=()=>step(-1);s.onchange=show;
el('split').oninput=e=>el('frame').style.setProperty('--cut',e.target.value+'%');s.value='2_0';show();
</script></main></html>
"@ | Set-Content "$out/Compare-$Enhanced-$Stock.html" -Encoding utf8
