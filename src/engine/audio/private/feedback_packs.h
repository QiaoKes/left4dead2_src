// SPDX-License-Identifier: GPL-3.0-only
#pragma once
namespace combat_hud {
static int selectedPack=-1;
static void PackChanged(IConVar*,const char*,float){ selectedPack=-1; }
static ConVar packId("cl_killmarker_pack","HKS_CODMW3",FCVAR_ARCHIVE,"Feedback sound pack folder",PackChanged);
// Old configs stored numeric slots. Save only the folder on the next config write.
CON_COMMAND_F(cl_killmarker_bank,"Import an old feedback sound slot",FCVAR_HIDDEN){
    if(args.ArgC()==2) packId.SetValue(LegacyPack(atoi(args[1])));
}
class SoundPacks final : public ISoundPacks {
    struct Pack {
        std::string id,label,files[SlotCount];
    };
    struct Less {
        bool operator()(const char *a,const char *b) const { return Q_stricmp(a,b)<0; }
    };
    std::vector<Pack> list;
    // Keys point into the immutable list, published once after sorting.
    std::map<const char*,int,Less> keys;
    std::atomic<bool> ready{false};

    static bool Wave(const std::string &path){
        auto *fs=g_pFullFileSystem;
        auto file=fs->Open(path.c_str(),"rb","GAME");
        if(!file) return false;
        bool ok=ValidWave(fs->Size(file),[&](int pos,unsigned char *dest,int n){
            fs->Seek(file,pos,FILESYSTEM_SEEK_HEAD);
            return fs->Read(dest,n,file)==n;
        });
        fs->Close(file);
        return ok;
    }
    static std::string Title(const std::string &path,const char *id){
        auto *fs=g_pFullFileSystem;
        auto file=fs->Open(path.c_str(),"rb","GAME");
        if(!file) return id;
        char text[65]{};
        int n=fs->Read(text,64,file);
        fs->Close(file);
        while(n>0 && (text[n-1]=='\n' || text[n-1]=='\r')) text[--n]=0;
        if(n<=0 || n>60 || text[0]=='#') return id;
        for(int i=0;i<n;++i) if((unsigned char)text[i]<32) return id;
        return text;
    }
    void Add(const char *id){
        const auto prefix=std::string(Root)+id+"/";
        Pack pack;
        pack.id=id;
        pack.label=Title(prefix+"name.txt",id);
        for(int i=0;i<SlotCount;++i){
            auto path=prefix+CueFiles[i];
            if(Wave(path)) pack.files[i]=path;
            else if(i==Hit && Q_stricmp(id,"gvhbox")) return;
        }
        list.push_back(std::move(pack));
    }
public:
    void Discover() override {
        if(ready.load()) return;
        Add("gvhbox");
        auto *fs=g_pFullFileSystem;
        FileFindHandle_t h=FILESYSTEM_INVALID_FIND_HANDLE;
        for(const char *id=fs->FindFirstEx(CFmtStr("%s*",Root),"GAME",&h);id;id=fs->FindNext(h)){
            if(!fs->FindIsDirectory(h) || !ValidPackId(id) || !Q_stricmp(id,"gvhbox")) continue;
            Add(id);
        }
        if(h!=FILESYSTEM_INVALID_FIND_HANDLE) fs->FindClose(h);
        auto cmp=[](const Pack &a,const Pack &b){ return Q_stricmp(a.id.c_str(),b.id.c_str()); };
        std::sort(list.begin()+1,list.end(),[&](auto &a,auto &b){return cmp(a,b)<0;});
        list.erase(std::unique(list.begin()+1,list.end(),[&](auto &a,auto &b){return cmp(a,b)==0;}),list.end());
        for(int i=0;i<int(list.size());++i)
            for(int j=0;j<SlotCount;++j)
                if(!list[i].files[j].empty()) keys.emplace(list[i].files[j].c_str(),i*SlotCount+j);
        selectedPack=-1;
        ready.store(true);
    }
    int Count() const override { return ready.load()?int(list.size()):0; }
    int Selected() override {
        if(selectedPack<0 && Count()){
            selectedPack=0;
            for(int i=1;i<Count();++i)
                if(!Q_stricmp(Id(i),packId.GetString())){selectedPack=i;break;}
        }
        return selectedPack<0?0:selectedPack;
    }
    const char *Id(int i) const override { return list[i].id.c_str(); }
    const char *Label(int i) const override { return list[i].label.c_str(); }
    const char *Sample(int i,int slot) const override {
        const auto &file=list[i].files[slot];
        return file.empty()?nullptr:file.c_str()+sizeof("sound/")-1;
    }
    int CacheKey(const char *path) const {
        if(!ready.load() || Q_strnicmp(path,Root,sizeof(Root)-1)) return -1;
        auto it=keys.find(path);
        return it==keys.end()?-1:it->second;
    }
};
static SoundPacks catalog;
EXPOSE_SINGLE_INTERFACE_GLOBALVAR(SoundPacks,ISoundPacks,CatalogVersion,catalog);
}
