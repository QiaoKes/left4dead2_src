'use strict';

const { test } = require('node:test');
const assert = require('node:assert/strict');
const { derive, dataVtf, smooth, surfaceVmt } = require('../../scripts/ai-floor-surface.cjs');
const { buildVtf, pixelBytes } = require('../../scripts/concrete-vtf.cjs');

test('constant concrete stays neutral with linear, opaque data at every level', () => {
    const n = 32, albedo = buildVtf(Buffer.alloc(n*n*3,128),n);
    const { detail, normal, orm } = derive(albedo,n);
    for (const [bytes, bgra] of [[detail,[128,128,128,255]],[normal,[255,128,128,255]],[orm,[0,184,255,255]]]) {
        assert.equal(bytes.readUInt32LE(20),0);
        assert.equal(bytes.readUInt32LE(52),12);
        assert.equal(bytes[56],6);
        assert.equal(bytes.length,80+pixelBytes(n));
        for (let p = 80; p < bytes.length; p += 4)
            assert.deepEqual([...bytes.subarray(p,p+4)],bgra);
    }
});

test('periodic filter wraps all four edges and normal gradients point toward lower heights', () => {
    const n = 64, impulse = new Float32Array(n*n);
    impulse[0] = 9;
    const blurred = smooth(impulse,n,1);
    for (const i of [0,n-1,n*(n-1),n*n-1]) assert.equal(blurred[i],1);
    const rgb = Buffer.alloc(n*n*3,128);
    for (let y = 0; y < n; ++y) for (let x = 0; x < n; ++x)
        if (x < 3 || y < 3) rgb.fill(50,3*(n*y+x),3*(n*y+x+1));
    const { normal, orm } = derive(buildVtf(rgb,n),n);
    const p = normal.length - n*n*4;
    assert(normal[p+4*(n*32+3)+2] < 128);
    assert(normal[p+4*(n*3+32)+1] < 128);
    for (let i = 80; i < normal.length; i += 4) {
        const len = Math.hypot(...[0,1,2].map(c => normal[i+c]/127.5-1));
        assert(Math.abs(len-1) < .008);
        assert.equal(orm[i],0);
        assert(orm[i+1] >= 142 && orm[i+1] <= 225 && orm[i+2] >= 224);
    }
});

test('secondary detail level matches the stock mip and cannot affect top level', () => {
    const a = new Float32Array(3*16*16).fill(.5), b = new Float32Array(3*8*8).fill(.25);
    const map = dataVtf('detail',a,16,b);
    assert.equal(map[80],64);
    assert.equal(map[80+pixelBytes(8)-2],64);
    assert.equal(map[80+pixelBytes(8)],128);
    assert.throws(() => dataVtf('normal',a,16,b));
});

test('detail and full variants share the albedo mapping and mode-zero detail fields', () => {
    const source = 'LightmappedGeneric\n{\n$baseTexture "concrete/concrete_floor_02"\n$surfaceprop concrete\n}\n';
    const detail = surfaceVmt(source,false), full = surfaceVmt(source,true);
    assert(full.startsWith(detail.trimEnd().slice(0,-1)));
    assert.match(detail,/scale 4 4 rotate 0 translate 0 0/);
    assert.match(detail,/"\$detailblendmode" "0"/);
    assert.doesNotMatch(detail,/\$pbr/);
    for (const field of ['version','basecolor','normal','orm','probe']) assert(full.includes('"$pbr'+field+'"'));
});
