'use strict';

// Offline C1 experiment. Reuse the reviewed 2K stock-mip albedo byte for byte.
// node scripts/ai-floor-surface.cjs slabs-2k pilot-v1
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const { createHash } = require('node:crypto');
const { execFileSync } = require('node:child_process');
const { header, pixelBytes, validateVtf } = require('./concrete-vtf.cjs');
const { stockFloor } = require('./ai-floor-source.cjs');
const { describePng, scaledVmt, options } = require('./ai-floor-export.cjs');
const { indexVpk, mapInputs, verifyConcrete } = require('./world-pbr.cjs');
const repo = path.resolve(__dirname, '..'), perf = path.join(repo, 'build/perf');
const base = 'concrete/concrete_floor_02', key = 'materials/' + base + '.vmt';
const probe = 'maps/c1m2_streets/c2432_5120_489';
const stem = 'enhanced/courtyard/concrete_floor_02_';
const sha = bytes => createHash('sha256').update(bytes).digest('hex');
const clamp = (x, lo, hi) => Math.min(hi, Math.max(lo, x));

// Periodic separable box average. Keep seams and aggregates in register across the UV wrap.
function smooth(src, n, r) {
    const tmp = new Float32Array(src.length), dst = new Float32Array(src.length);
    const mask = n - 1;
    for (let y = 0; y < n; ++y) for (let x = 0; x < n; ++x) {
        let sum = 0;
        for (let j = -r; j <= r; ++j) sum += src[y*n + ((x+j)&mask)];
        tmp[y*n+x] = sum / (2*r+1);
    }
    for (let y = 0; y < n; ++y) for (let x = 0; x < n; ++x) {
        let sum = 0;
        for (let j = -r; j <= r; ++j) sum += tmp[((y+j)&mask)*n+x];
        dst[y*n+x] = sum / (2*r+1);
    }
    return dst;
}

function luma(vtf, n) {
    const offset = vtf.readUInt32LE(12) + (pixelBytes(n) - n*n*4);
    const pixels = new Float32Array(n*n);
    for (let i = 0, p = offset; i < pixels.length; ++i, p += 4)
        pixels[i] = .0722 * vtf[p] + .7152 * vtf[p+1] + .2126 * vtf[p+2];
    return pixels;
}

// Linear RGB data mips, averaging decoded vectors and normalizing only at write time.
function dataVtf(kind, src, size, stockDetail) {
    assert(['detail','normal','orm'].includes(kind));
    assert(size >= 2 && size <= 2048 && !(size & (size-1)) && src.length === size*size*3);
    const meta = header(size, [0,0,0], 0);
    const file = Buffer.alloc(meta.length + pixelBytes(size));
    let offset = file.length;
    for (let n = size; n >= 1; n /= 2) {
        if (stockDetail && n === size/2) {
            assert(kind === 'detail' && stockDetail.length === n*n*3);
            src = stockDetail;
        }
        offset -= 4*n*n;
        for (let i = 0, p = offset; i < src.length; i += 3, p += 4) {
            let r = src[i], g = src[i+1], b = src[i+2];
            if (kind === 'normal') {
                const inv = .5 / Math.hypot(r,g,b);
                r = .5 + r*inv; g = .5 + g*inv; b = .5 + b*inv;
            }
            file[p] = Math.round(255*b);
            file[p+1] = Math.round(255*g);
            file[p+2] = Math.round(255*r);
            file[p+3] = 255;
        }
        if (n === 1) break;
        const dst = new Float32Array(src.length / 4);
        for (let y = 0, j = 0; y < n; y += 2) for (let x = 0; x < n; x += 2) {
            for (let c = 0; c < 3; ++c) {
                const i = 3 * (y*n+x) + c;
                dst[j++] = (src[i] + src[i+3] + src[i+3*n] + src[i+3*n+3]) * .25;
            }
        }
        src = dst;
    }
    assert.equal(offset, meta.length);
    meta.copy(file);
    return file;
}

function detailBand(y, n, gain) {
    const low = smooth(y,n,5), out = new Float32Array(3*n*n);
    for (let i = 0; i < y.length; ++i) {
        // Limit darkening of the already dark expansion joints. Mode 0 has neutral 0.5.
        const v = .5 + clamp((y[i]-low[i])*gain/255, -.18, .18);
        out[3*i] = out[3*i+1] = out[3*i+2] = v;
    }
    return out;
}

function derive(vtf, n = 1024) {
    const y = luma(vtf,n), mid = smooth(y,n,1), low = smooth(y,n,7);
    const height = new Float32Array(n*n), normal = new Float32Array(3*n*n), orm = new Float32Array(3*n*n);
    for (let i = 0; i < y.length; ++i) {
        // A bounded relief estimate, not measured geometry. Ignore slow albedo changes.
        const coarse = (mid[i]-low[i])/255, fine = (y[i]-mid[i])/255;
        height[i] = clamp(3*coarse + 1.1*fine, -.62, .32);
        orm[3*i] = 1 + clamp(.45*coarse, -.12, 0);
        orm[3*i+1] = clamp(.72 - .8*coarse - .24*fine, .56, .88);
        orm[3*i+2] = 0;
    }
    const m = n-1;
    for (let v = 0; v < n; ++v) for (let u = 0; u < n; ++u) {
        const i = 3*(v*n+u);
        const x = .5*(height[v*n+((u-1)&m)] - height[v*n+((u+1)&m)]);
        const z = .5*(height[((v-1)&m)*n+u] - height[((v+1)&m)*n+u]);
        const inv = 1 / Math.hypot(x,z,1);
        normal[i] = x*inv; normal[i+1] = z*inv; normal[i+2] = inv;
    }
    // The base switches to stock at 512. Match that transition instead of overlaying
    // AI grain on unrelated stock grain. Lower detail levels naturally converge to grey.
    return {
        detail: dataVtf('detail',detailBand(y,n,.85),n,detailBand(luma(vtf,n/2),n/2,1.55)),
        normal: dataVtf('normal',normal,n),
        orm: dataVtf('orm',orm,n)
    };
}

function surfaceVmt(original, full) {
    const fields = { $detail: stem+'detail', $detailscale: 1, $detailblendmode: 0, $detailblendfactor: .72 };
    if (full) Object.assign(fields, { $pbrversion: 1, $pbrbasecolor: base, $pbrnormal: stem+'normal',
        $pbrorm: stem+'orm', $pbrprobe: probe });
    return scaledVmt(original,2048).trimEnd().slice(0,-1) +
        Object.entries(fields).map(([k,v]) => '    "' + k + '" "' + v + '"').join('\n') + '\n}\n';
}

function exportSurface(input, name) {
    for (const arg of [input,name]) options('2k','stock',arg);
    const from = path.join(perf,'ai-floor-export',input);
    const source = JSON.parse(fs.readFileSync(path.join(from,'manifest.json')));
    const stock = stockFloor();
    assert.deepEqual(source.dependencies, stock.dependencies, 'Changed stock input');
    assert.equal(source.texture.name,'materials/'+base+'.vtf');
    assert(source.tier === '2k' && source.mode === 'stock' && source.stockMipMax === 512);
    assert.deepEqual(describePng(fs.readFileSync(path.join(from,'model.png')),2048),source.model);
    assert(!source.model.upscaled, 'Use the assembled 2K or larger source');
    const image = fs.readFileSync(path.join(from,'source',source.texture.name));
    validateVtf(image,source.texture,2048,source.model.sha256);
    const map = mapInputs(path.join(repo,'build/windows/x64/release/game/left4dead2/maps/c1m2_streets.bsp'));
    assert(map.direct.has(key) && !map.embedded.has(key) && !map.embedded.has(source.texture.name));
    const probes = ['.vtf','.hdr.vtf'].map(ext => map.embedded.get('materials/'+probe+ext));
    assert(probes.every(Boolean),'Missing courtyard probe');
    const root = path.join(perf,'ai-floor-surface'), run = path.join(root,name);
    for (const dir of [path.join(repo,'build'),perf,root]) {
        if (!fs.existsSync(dir)) fs.mkdirSync(dir);
        assert(!fs.lstatSync(dir).isSymbolicLink(), 'Linked output directory');
    }
    fs.mkdirSync(run);
    const maps = derive(image);
    for (const variant of ['detail','full']) {
        const full = variant === 'full', folder = path.join(run,variant);
        const fixture = 'floor-surface-'+name+'-'+variant;
        const stage = path.join(folder,'source'), mount = path.join(folder,'mount');
        assert(!fs.existsSync(path.join(perf,'fixtures',fixture)), 'Use a fresh fixture name');
        const files = new Map([[key,Buffer.from(surfaceVmt(stock.vmt.toString('utf8'),full))],[source.texture.name,image]]);
        for (const type of full ? ['detail','normal','orm'] : ['detail']) files.set('materials/'+stem+type+'.vtf',maps[type]);
        for (const [file,bytes] of files) {
            fs.mkdirSync(path.dirname(path.join(stage,file)),{recursive:true});
            fs.writeFileSync(path.join(stage,file),bytes);
        }
        execFileSync('pwsh',['-NoProfile','-File',path.join(repo,'tests/runtime/new-fixture-vpk.ps1'),
            '-Name',fixture,'-Source',stage],{windowsHide:true});
        const archive = path.join(mount,'addons/floor.vpk');
        fs.mkdirSync(path.dirname(archive),{recursive:true});
        fs.copyFileSync(path.join(perf,'fixtures',fixture,'pak01_dir.vpk'),archive);
        verifyConcrete(archive,{key,base,probe},source.texture,!full);
        const readback = new Map();
        indexVpk(archive,new Set(files.keys()),readback);
        const entries = Array.from(files,([file,bytes]) => {
            assert(readback.get(file)?.data.equals(bytes),'VPK mismatch: '+file);
            return { file, sha256: sha(bytes), bytes: bytes.length };
        });
        const manifest = { version:1, variant, input, model:source.model, texture:source.texture, stockMipMax:512,
            dependencies:[...stock.dependencies,...(full ? probes : [])], entries, sha256:sha(fs.readFileSync(archive)),
            dataMaps:{ width:1024, height:1024, colorSpace:'linear', format:'BGRA8888', mips:11 }, localTestOnly:true };
        fs.writeFileSync(path.join(folder,'manifest.json'),JSON.stringify(manifest,null,2)+'\n');
        fs.writeFileSync(path.join(mount,'addonlist.txt'),'"AddonList" { "floor.vpk" "1" }\n');
        console.log('ReferenceRoot: '+mount);
    }
}
if (require.main === module) {
    assert.equal(process.argv.length,4,'Usage: node scripts/ai-floor-surface.cjs <AI export name> <new run name>');
    exportSurface(...process.argv.slice(2));
}
module.exports = { derive, dataVtf, smooth, surfaceVmt };
