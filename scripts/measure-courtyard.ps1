#requires -Version 7.0
param(
    [Parameter(Mandatory)][ValidatePattern('^[0-9a-f]{10}$')][string]$Stock,
    [Parameter(Mandatory)][ValidatePattern('^[0-9a-f]{10}$')][string]$Candidate,
    [switch]$Motion,
    [switch]$Reload
)
$ErrorActionPreference='Stop'
$root=Join-Path $PSScriptRoot '../build/perf'
Add-Type -AssemblyName System.Drawing
if (!('FloorLuma' -as [type])) {
Add-Type -TypeDefinition @"
using System;
public static class FloorLuma {
    // Mean absolute horizontal and vertical differences of non-overlapping box averages.
    static double Delta(double[] y, int w, int h, int n) {
        var prev = new double[w/n];
        double sum=0;
        int count=0;
        for(int j=0;j<h;j+=n) {
            double left=0;
            for(int i=0;i<w;i+=n) {
                double v=0;
                for(int r=0;r<n;r++)
                    for(int c=0;c<n;c++) v+=y[(j+r)*w+i+c];
                v/=n*n;
                if(i>0) { sum+=Math.Abs(v-left); count++; }
                if(j>0) { sum+=Math.Abs(v-prev[i/n]); count++; }
                left=prev[i/n]=v;
            }
        }
        return sum/count;
    }
    public static double[] Measure(byte[] b,int w,int h) {
        var y=new double[w*h];
        double sum=0;
        for(int i=0;i<y.Length;i++) {
            y[i]=.0722*b[3*i]+.7152*b[3*i+1]+.2126*b[3*i+2];
            sum+=y[i];
        }
        double fine=Delta(y,w,h,1), mid=Delta(y,w,h,4);
        Array.Sort(y);
        return new[]{sum/y.Length,y[y.Length*9/10]-y[y.Length/10],fine,mid};
    }
}
"@
}
function Read-Capture($id) {
    $dir="$root/pbr_world-vis_$id"
    $cmd=Get-Content "$dir/args.txt" -Raw
    $log=Get-Content "$dir/console.log" -Raw
    $scriptText=(Get-Content "$dir/scenario.txt" -Raw).Replace("vis_$id",'vis')
    $end=if ($Reload -and $id -eq $Candidate) { 'DDS_RELOAD_END' } else { 'PBR_WORLD_END' }
    if ((Get-Content "$dir/exit.txt") -ne '0' -or $log -notmatch $end) { throw "Incomplete capture $id" }
    if ($Reload) {
        if ($Motion -or $scriptText -notmatch '(?m)^getpos\s*$') { throw 'Require a fixed reload comparison' }
        $scriptText=($scriptText -split '(?m)^getpos\s*$',2)[0]
    }
    if ($Motion) {
        if ($cmd -match '-testfullmip' -or $scriptText -notmatch '(?m)^mat_force_tonemap_scale 0\s*$') {
            throw "Expected normal mips and automatic exposure for $id"
        }
    } else {
        if ($scriptText -notmatch '(?m)^mat_force_tonemap_scale 1\s*$' -or
            $cmd -notmatch '-testfullmip (\S+)') { throw "Incomplete fixed camera capture $id" }
        $target=[regex]::Escape($Matches[1])
        if ($log -notmatch "Texture comparison: $target mapping=(\d+x\d+) .*? skipped=0 ") { throw "Missing full mip $id" }
    }
    if ($cmd -notmatch '-dx11quality ([0-3])\b') { throw "Missing preset $id" }
    $quality=$Matches[1]
    if ((Get-Content "$dir/game.log" -Raw) -notmatch 'ShaderAPI: connected shaderapidx(9|11)\.dll') { throw "Unknown backend $id" }
    $backend=$Matches[1]
    $poses=[regex]::Matches($log,'(?m)^setpos (.+);setang (.+)$')
    if ($poses.Count -lt 2) { throw "Missing camera $id" }
    if ($Motion -and $poses.Count -ne 32) { throw "Expected 32 motion poses for $id" }
    $pose=foreach ($p in $poses) { [double[]]($p.Groups[1].Value.Split(' ')+$p.Groups[2].Value.Trim().Split(' ')) }
    $hashes=Import-Csv "$dir/hashes.csv"
    if ($hashes.Count -lt 5 -or $pose.Count -ne 6*$poses.Count) { throw "Incomplete evidence $id" }
    $settings=$cmd -replace '-dx11tracetexture \S+|-testfullmip \S+|-readonlyaddons "[^"]+"|-pbrpackroot "[^"]+"|-tracevpk \S+|-localbaseline|-vpk "[^"]+"|-precachetrace|vis_[a-f0-9]{10}', '' -replace '\s+',' '
    [pscustomobject]@{Dir=$dir;Cmd=$cmd;Backend=$backend;Quality=$quality;Pose=$pose;Oblique=($scriptText -match '(?m)^setang_exact 19 115 0')
        Signature=@($settings.Trim(),$scriptText,($hashes.Hash -join ','),$backend) -join '|'}
}
function Measure-Region($dir,$shot,$roi,$prefix='pbr_world') {
    $bmp=[Drawing.Bitmap]::new("$dir/${prefix}_$shot.jpg")
    try {
        if ($bmp.Width -ne 1280 -or $bmp.Height -ne 720) { throw 'Expected 1280x720' }
        $rect=[Drawing.Rectangle]::new($roi[0],$roi[1],$roi[2],$roi[3])
        $bits=$bmp.LockBits($rect,[Drawing.Imaging.ImageLockMode]::ReadOnly,[Drawing.Imaging.PixelFormat]::Format24bppRgb)
        try {
            $stride=3*$rect.Width
            $data=[byte[]]::new($stride*$rect.Height)
            for ($y=0;$y -lt $rect.Height;$y++) {
                [Runtime.InteropServices.Marshal]::Copy([IntPtr]::Add($bits.Scan0,$y*$bits.Stride),$data,$y*$stride,$stride)
            }
            [FloorLuma]::Measure($data,$rect.Width,$rect.Height)
        } finally { $bmp.UnlockBits($bits) }
    } finally { $bmp.Dispose() }
}
$a=Read-Capture $Stock
$b=Read-Capture $Candidate
if ($a.Cmd -notmatch '-localbaseline\b' -or $a.Cmd -match '-vpk|-readonlyaddons|-pbrpackroot' -or $a.Signature -cne $b.Signature) {
    throw 'Require stock first and matching backend, binaries, settings and scenario.'
}
if ($Reload) {
    if ($b.Pose.Count -ne 18 -or $b.Cmd -notmatch '-pbrpackroot ') { throw 'Expected three reload views' }
    for ($i=0;$i -lt 18;$i++) {
        if ([math]::Abs($a.Pose[$i%6]-$b.Pose[$i]) -gt 0.01) { throw 'Reload camera mismatch' }
    }
    $rows=foreach ($shot in 'floor','enabled','disabled','enabled_again') {
        $roi=480,370,560,208
        $v=if ($shot -eq 'floor') { Measure-Region $a.Dir $shot $roi } else { Measure-Region $b.Dir $shot $roi 'dds' }
        [pscustomobject]@{Shot=$shot;Mean=$v[0];Delta1=$v[2];Delta4=$v[3]}
    }
    $rows | ConvertTo-Json | Set-Content "$root/courtyard-reload-$Stock-$Candidate.json"
    $rows
    return
}
if ($Motion) {
    if ($a.Oblique) {
        foreach ($capture in $a,$b) {
            foreach ($frame in 0..31) {
                $goal=@((2300+2*$frame),(4760+$frame),500,19,115,0)
                foreach ($j in 0..5) {
                    if ([math]::Abs($capture.Pose[6*$frame+$j]-$goal[$j]) -gt .01) { throw "Unsettled lateral camera $frame" }
                }
            }
        }
    }
    # A fixed screen region moves over the floor. Compare trends within each
    # sequence and preserve actual poses, never subtract unregistered frames.
    $rows=foreach ($capture in $a,$b) {
        $previous=$null
        foreach ($frame in 0..31) {
            $shot='move_'+$frame.ToString('D2')
            $values=Measure-Region $capture.Dir $shot (480,370,560,208)
            $offset=6*$frame
            # A two-render-frame hold can hit the same simulation tick twice.
            # Preserve the actual pitch step and interpolation lag for review.
            $pitch=$capture.Pose[$offset+3]
            [pscustomobject]@{Capture=(Split-Path $capture.Dir -Leaf);Frame=$frame
                Pose=$capture.Pose[$offset..($offset+5)];Mean=[math]::Round($values[0],3)
                PitchStep=if ($frame) {[math]::Round($pitch-$capture.Pose[$offset-3],3)}
                PitchError=[math]::Round($pitch-$(if ($a.Oblique) {19} else {37+$frame}),3)
                Delta1=[math]::Round($values[2],3);Delta4=[math]::Round($values[3],3)
                MeanStep=if ($previous) {[math]::Round($values[0]-$previous[0],3)}
                DetailStep=if ($previous) {[math]::Round($values[2]-$previous[2],3)}}
            $previous=$values
        }
    }
    $rows | ConvertTo-Json -Depth 4 | Set-Content "$root/courtyard-motion-$Stock-$Candidate.json"
    $rows
    return
}
for ($i=0;$i -lt 12;$i++) {
    if ([math]::Abs($a.Pose[$i]-$b.Pose[$i]) -gt 0.01) { throw 'Camera mismatch' }
}
$rows=foreach ($shot in 'floor','close','light') {
    $roi=if ($shot -eq 'close') {360,230,680,328} else {480,370,560,208}
    $x=Measure-Region $a.Dir $shot $roi
    $y=Measure-Region $b.Dir $shot $roi
    foreach ($i in 0..3) {
        $ratio=$y[$i]/$x[$i]
        $flag=if ($i -eq 0) {
            if ([math]::Abs($ratio-1) -gt 0.1) {'review'} else {'pending'}
        } elseif ($ratio -lt 0.9) {'hold'} elseif ($ratio -gt 1.5) {'review'} else {'pending'}
        [pscustomobject]@{Shot=$shot;Region=$roi -join ',';Metric=('mean','p90-p10','delta1','delta4')[$i]
            Stock=[math]::Round($x[$i],3);Candidate=[math]::Round($y[$i],3);Ratio=[math]::Round($ratio,3);Flag=$flag}
    }
}
@{Stock=$Stock;Candidate=$Candidate;Backend=$a.Backend;Quality=$a.Quality;Rows=$rows} |
    ConvertTo-Json -Depth 4 | Set-Content "$root/courtyard-$Stock-$Candidate.json"
$rows
