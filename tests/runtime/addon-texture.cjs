'use strict';
const fs = require('node:fs');
const path = require('node:path');
function fixtureTexture(rgb) {
    const data = Buffer.alloc(144);
    data.write('VTF\0');
    for (const [at, value] of [[4, 7], [8, 2], [12, 80], [20, 0x300], [57, 0xffffffff]])
        data.writeUInt32LE(value, at);
    data[16] = data[18] = 4;
    data[24] = data[56] = data[63] = 1;
    data.writeFloatLE(1, 48);
    data.fill(Buffer.from([...rgb, 255]), 80);
    return data;
}

const [dir, variant] = process.argv.slice(2);
const file = path.join(dir, 'concrete_floor_02');
if (!['world-material', 'world-vtf'].includes(variant)) throw Error('Invalid fixture');
const material = variant === 'world-material';
fs.writeFileSync(file + '.vtf', fixtureTexture(material ? [180,80,80] : [80,180,80]));
if (material) fs.writeFileSync(file + '.vmt', '"LightmappedGeneric" { "$basetexture" "concrete/concrete_floor_02" }');
