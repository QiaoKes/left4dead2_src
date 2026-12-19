// SPDX-License-Identifier: GPL-3.0-only
#pragma once
namespace combat_hud {
enum CueSlot { Hit=0, Kill=8, HeadKill, Special, SpecialHead, HeadHit, Boss, SlotCount };
constexpr int CueSlotFor(int level,bool lethal,bool boss){
    if(!lethal) return level==1?HeadHit:Hit;
    if(boss) return Boss;
    return level>=2 ? (level&1?SpecialHead:Special) : (level?HeadKill:Kill);
}
inline constexpr char Root[]="sound/reborn/loud/";
inline constexpr const char *CueFiles[SlotCount]={
    "hit1.wav","hit2.wav","hit3.wav","hit4.wav","hit5.wav","hit6.wav","hit7.wav","hit8.wav",
    "kill.wav","headkill.wav","special.wav","specialhead.wav","headhit.wav","boss.wav"
};
inline constexpr char CatalogVersion[]="RebornSoundPacks001";
class ISoundPacks {
public:
    virtual void Discover()=0;
    virtual int Count() const=0;
    virtual int Selected()=0;
    virtual const char *Id(int index) const=0;
    virtual const char *Label(int index) const=0;
    virtual const char *Sample(int index,int slot) const=0;
};
inline ISoundPacks *packs=nullptr;
constexpr int PageSize=8;
constexpr int PageCount(int count){ return count>0?(count+PageSize-1)/PageSize:1; }
constexpr int PageRows(int count,int page){
    int left=count-page*PageSize;
    return left>PageSize?PageSize:left>0?left:0;
}
constexpr const char *LegacyPack(int id){
    return id==2?"custom1":id==3?"custom2":id==4?"custom3":id==5?"custom4":"gvhbox";
}
// A single directory component that is safe to persist in a quoted cfg value.
constexpr bool ValidPackId(const char *id){
    if(!id || !*id || *id=='.' || *id==' ' || *id=='#') return false;
    int n=0;
    for(;id[n];++n){
        unsigned char c=id[n];
        if(n>=96 || c<32 || c==127 || c=='/' || c==92 || c==34 || c==';' ||
           c==':' || c=='*' || c=='?' || c=='<' || c=='>' || c=='|') return false;
    }
    return id[n-1]!=' ' && id[n-1]!='.';
}
// Read only RIFF chunk headers and the PCM format, never the sample payload.
template<class Read>
bool ValidWave(unsigned size,Read read){
    if(size<46 || size>1048576) return false;
    unsigned char buf[16];
    auto u16=[&](int i){ return unsigned(buf[i]) | (unsigned(buf[i+1])<<8); };
    auto u32=[&](int i){ return u16(i) | (u16(i+2)<<16); };
    if(!read(0,buf,12) || u32(0)!=0x46464952 || u32(4)!=size-8 || u32(8)!=0x45564157) return false;
    bool pcm=false;
    for(unsigned pos=12;pos+8<=size;){
        if(!read(pos,buf,8)) return false;
        unsigned tag=u32(0), n=u32(4);
        pos+=8;
        if(n>size-pos) return false;
        if(tag==0x20746d66){ // fmt
            if(n<16 || !read(pos,buf,16)) return false;
            pcm=u16(0)==1 && u16(2)==1 && u32(4)==44100 && u32(8)==88200 && u16(12)==2 && u16(14)==16;
        }
        if(tag==0x61746164) return pcm && n && n%2==0 && n<=4*88200; // data
        pos+=n+(n&1);
    }
    return false;
}
constexpr int FallbackSlot(int slot){
    return slot==Boss?Special:slot==SpecialHead?HeadKill:slot==HeadKill || slot==Special?Kill:Hit;
}
}
