'use strict';
// Read-only inspection of the shipped C1 coop inputs. Does not simulate entity I/O.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const { indexVpk, mapInputs } = require('./world-pbr.cjs');
const awning = 'models/destruction_tanker/destruction_awning.mdl';

function entityLump(data, patch) {
    const headerSize = patch ? 20 : 1036;
    assert(data.length >= headerSize, 'Truncated entity header');
    if (patch) assert.equal(data.readUInt32LE(4), 0, 'Expected entity LMP');
    else {
        assert.equal(data.toString('latin1',0,4),'VBSP');
        assert.equal(data.readUInt32LE(4),21);
    }
    const start = data.readUInt32LE(patch ? 0 : 12);
    const size = data.readUInt32LE(patch ? 12 : 16);
    assert(start >= headerSize && size && start+size <= data.length, 'Invalid entity lump extent');
    const text = data.toString('latin1',start,start+size);
    assert(text.endsWith('\0'), 'Missing entity terminator');
    const entities = [];
    // Keep all output values. In particular each maker has several OnEntitySpawned keys.
    const token = /\s*(?:\{|\}|"([^"]*)"\s+"([^"]*)")/y;
    let current;
    for (let pos=0; pos<text.length-1;) {
        token.lastIndex = pos;
        const match = token.exec(text);
        if (!match && !text.slice(pos,-1).trim()) break;
        assert(match,'Invalid entity text at '+pos);
        pos = token.lastIndex;
        if (match[1] !== undefined) {
            assert(current,'Key outside entity');
            (current[match[1].toLowerCase()] ??= []).push(match[2]);
        } else if (match[0].endsWith('{')) {
            assert(!current,'Nested entity');
            current = Object.create(null);
        } else {
            assert(current?.classname,'Missing entity class');
            entities.push(current);
            current = undefined;
        }
    }
    assert(!current && entities.length,'Incomplete entity lump');
    return {revision:data.readUInt32LE(patch ? 16 : 1032), entities};
}

function mannequinInputs(entities) {
    const named = name => entities.filter(e=>e.targetname?.[0] === name);
    const template = name => named(name).find(e=>e.classname[0] === 'point_template');
    const member = template('@template_mannequin1')?.template03?.[0];
    const setups = ['female','male'].map(gender=>{
        const name = '@template_mannequin_setup_'+gender;
        const setup = template(name);
        const makers = entities.filter(e=>e.classname[0] === 'env_entity_maker' && e.entitytemplate?.[0] === name);
        return {name, present:!!setup, hammerId:setup?.hammerid?.[0], makers:makers.length,
            forceSpawn:makers.filter(e=>e.onentityspawned?.includes(name+'\x1bForceSpawn\x1b\x1b0\x1b-1')).length,
            killAfterSecond:!!setup?.onentityspawned?.includes('!self\x1bKill\x1b\x1b1\x1b-1')};
    });
    return {member, memberCount:member ? named(member).length : null, setups};
}

function modelInputs(data) {
    assert(data.length >= 320 && data.toString('latin1',0,4)==='IDST' && data.readUInt32LE(4)===49,'Expected MDL v49');
    assert.equal(data.readUInt32LE(76),data.length,'Truncated MDL');
    const n = data.readUInt32LE(156), table = data.readUInt32LE(160);
    const kv = data.readUInt32LE(312), size = data.readUInt32LE(316);
    assert(table>=320 && table+n*216 <= data.length && kv>=320 && kv+size<=data.length,'Invalid MDL extent');
    const bones = [];
    for (let i=0; i<n; ++i) {
        const row = table+i*216, offset = row+data.readInt32LE(row);
        assert(offset>=0 && offset<data.length,'Invalid bone name offset');
        const end = data.indexOf(0,offset);
        assert(end>offset,'Invalid bone name');
        bones.push(data.toString('latin1',offset,end).toLowerCase());
    }
    const block = data.toString('latin1',kv,kv+size).match(/\bbone_followers\s*\{([^{}]*)\}/i);
    const followers = [...(block?.[1] ?? '').matchAll(/"bone"\s+"([^"]+)"/gi)].map(m=>m[1]);
    return {bones:n, followers, missing:followers.filter(name=>!bones.includes(name.toLowerCase()))};
}

function inspect(root) {
    const wanted = new Set([awning,...['mapspawn','anv_mapfixes','c1_3_trafficmessage_frequency'].map(x=>'scripts/vscripts/'+x+'.nuc')]);
    const index = new Map();
    for (const folder of ['update','left4dead2_dlc3','left4dead2_dlc2','left4dead2_dlc1','left4dead2'])
        indexVpk(path.join(root,folder,'pak01_dir.vpk'),wanted,index);
    const files = [...wanted].map(name=>{
        const item = index.get(name);
        assert(item,'Missing stock entry '+name);
        return {name, source:path.relative(root,item.source), crc:item.crc.toString(16).padStart(8,'0')};
    });
    const maps = [];
    for (const name of ['c1m1_hotel','c1m2_streets','c1m3_mall','c1m4_atrium']) {
        const bsp = path.join(root,'left4dead2/maps',name+'.bsp');
        const update = path.join(root,'update/maps',name);
        const embedded = mapInputs(bsp).embedded;
        for (const key of wanted) assert(!embedded.has(key),'Map-local replacement '+key);
        const nav = fs.readFileSync(update+'.nav');
        assert(nav.length>=12 && nav.readUInt32LE(0)===0xfeedface,'Invalid NAV header');
        const map = {name,navVersion:nav.readUInt32LE(4),navSubVersion:nav.readUInt32LE(8)};
        for (const patch of [false,true]) {
            const {revision,entities} = entityLump(fs.readFileSync(patch ? update+'_l_0.lmp' : bsp),patch);
            const summary = {revision, count:entities.length};
            if (name==='c1m3_mall') summary.mannequins = mannequinInputs(entities);
            if (name==='c1m2_streets') summary.props = entities.filter(e=>e.model?.[0]===awning)
                .map(e=>({name:e.targetname?.[0], class:e.classname[0], hammerId:e.hammerid?.[0]}));
            map[patch ? 'coop' : 'bsp'] = summary;
        }
        maps.push(map);
    }
    return {files,model:modelInputs(index.get(awning).data),maps};
}

if (require.main===module) console.log(JSON.stringify(inspect(path.resolve(process.argv[2])),null,2));
module.exports = {entityLump,mannequinInputs,modelInputs};
