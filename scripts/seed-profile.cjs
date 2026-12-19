'use strict';
// Reuse immutable assets only between isolated copies on the repo volume.
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const {profileDirectory} = require('./check-runtime-layout.cjs');
const {populate} = require('./prepare-runtime.cjs');

function seedProfile(dest, sources) {
    const source = sources.find(dir => dir !== dest &&
        ['left4dead2/pak01_dir.vpk','left4dead2/gameinfo.txt','bin/dxsupport.cfg','steam_appid.txt']
            .every(file => fs.existsSync(path.join(dir,file))));
    assert(source,'No isolated content. Supply -Install with the original game root once.');
    for (const dir of [source,dest]) assert.equal(fs.realpathSync(dir),dir);
    for (const dir of ['left4dead2','left4dead2_dlc1','left4dead2_dlc2','left4dead2_dlc3','update','hl2','platform']) {
        const from = path.join(source,dir);
        if (!fs.existsSync(from)) continue;
        assert.equal(fs.realpathSync(from),from);
        populate(from,path.join(dest,dir),true);
    }
    fs.mkdirSync(path.join(dest,'left4dead2/testscripts'),{recursive:true});
    for (const name of ['bin/dxsupport.cfg','bin/vidcfg.bin','steam_appid.txt']) {
        const file = path.join(source,name);
        if (fs.existsSync(file) && !fs.existsSync(path.join(dest,name)))
            fs.copyFileSync(file,path.join(dest,name),fs.constants.COPYFILE_EXCL);
    }
}
if (require.main === module) {
    const game = name => path.join(profileDirectory(name),'game');
    seedProfile(game(process.argv[2]),[
        ...['dev','performance','diagnostics','release','debug'].map(game),
        path.resolve(__dirname,'../build/windows/x64/release/game')
    ]);
}
module.exports = {seedProfile};
