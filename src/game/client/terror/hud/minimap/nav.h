// SPDX-License-Identifier: GPL-3.0-only
// L4D2 Reborn contributors. GPLv3 section 7(b) applies only to authorized
// Reborn contributions. See README.md#attribution-under-gplv3-section-7b.
// Navigation credits: RagDoll (L4N_Minimap 0.1.19) and the Skeeto contributors.
// Skeeto d1be9474, adapted from RagDoll's L4N_Minimap 0.1.19.
// 2026-12-18: CRT allocation and dependencies supplied by the x64 minimap wrapper.
#pragma once

// Read-only L4D2 NAV v15/v16, subversions 10..14. No game file is modified.
// This bounded parser retains geometry and directed connections, not bot
// visibility or encounter data.
namespace nav {
constexpr unsigned MaxBytes=64u*1024*1024, MaxAreas=200000;
inline float Abs(float x){return x<0?-x:x;}
inline float Min(float a,float b){return a<b?a:b;}
inline float Max(float a,float b){return a>b?a:b;}
constexpr unsigned Invalid=0xffffffffu,MaxEdges=2000000;
struct Area {unsigned id,flags,spawn;float x1,y1,z1,x2,y2,z2,zNE,zSW;unsigned firstEdge=0,edgeCount=0;unsigned dirEnd[4]{};};
struct Ladder {unsigned id;float width;Vec top,bottom;float length;unsigned direction,upper[4],lower;};
struct LadderRef {unsigned area,id,down;};
struct LadderLink {unsigned from,to,ladder,down;};
static_assert(sizeof(Ladder)==60,"NAV ladder record layout");
struct Reader {
    const unsigned char* data;unsigned size,pos=0;bool ok=true;
    bool Skip(unsigned n){if(!ok||n>size-pos){ok=false;return false;}pos+=n;return true;}
    unsigned U8(){if(!ok||pos>=size){ok=false;return 0;}return data[pos++];}
    unsigned U16(){unsigned a=U8(),b=U8();return a|(b<<8);}
    unsigned U32(){unsigned a=U16(),b=U16();return a|(b<<16);}
    float F32(){union {unsigned u;float f;} v;v.u=U32();return v.f;}
    bool Array(unsigned n,unsigned width){if(!ok||!width||n>(size-pos)/width){ok=false;return false;}return Skip(n*width);}
    bool CString(){for(unsigned n=0;n<1024&&ok;++n)if(!U8())return ok;ok=false;return false;}
    bool Strings(){unsigned n=U16();for(unsigned i=0;i<n&&ok;++i){unsigned len=U16();if(len>4096){ok=false;break;}Skip(len);}return ok;}
};
// Sparse world-space grid, following the engine's area lookup model. Very
// large rectangles are kept once in a separate list instead of exploding the grid.
struct AreaGrid {
    struct Entry {unsigned area,next;int x,y;};
    static constexpr unsigned Buckets=16384,MaxRefs=MaxAreas*16;
    unsigned* heads=nullptr;Entry* entries=nullptr;
    unsigned used=0,capacity=0,wide=0,at=0;bool ready=false,failed=false;
    static int Cell(float n){return int(std::floor(n/256.f));}
    static unsigned Slot(int x,int y){return (unsigned(x)*73856093u^unsigned(y)*19349663u)&(Buckets-1);}
    void Clear(){if(heads)std::free(heads);if(entries)std::free(entries);*this={};}
    bool Put(unsigned i,int x,int y,unsigned& head){
        if(used==capacity){unsigned cap=capacity?capacity*2:512;if(cap>MaxRefs)cap=MaxRefs;if(cap<=used)return false;
            auto* p=static_cast<Entry*>(entries?std::realloc(entries,cap*sizeof(Entry)):std::malloc(cap*sizeof(Entry)));
            if(!p)return false;entries=p;capacity=cap;}
        entries[used]={i,head,x,y};head=++used;return true;
    }
    bool Step(const Area* areas,unsigned count,unsigned budget){
        if(failed||ready||!count)return false;
        if(!heads){heads=static_cast<unsigned*>(std::calloc(1,Buckets*sizeof(unsigned)));if(!heads){failed=true;return false;}}
        while(at<count&&budget--){
            const auto& a=areas[at];int x0=Cell(a.x1),x1=Cell(a.x2),y0=Cell(a.y1),y1=Cell(a.y2);bool ok=true;
            if((x1-x0+1)*(y1-y0+1)>16)ok=Put(at,0,0,wide);
            else for(int y=y0;y<=y1&&ok;++y)for(int x=x0;x<=x1&&ok;++x)ok=Put(at,x,y,heads[Slot(x,y)]);
            if(!ok){Clear();failed=true;return false;}++at;
        }
        ready=at==count;return ready;
    }
    template<class Visit> void Query(const Area* areas,unsigned count,float x0,float y0,float x1,float y1,Visit visit)const{
        if(!ready){for(unsigned i=0;i<count;++i)visit(i);return;}
        int left=Cell(x0),top=Cell(y0),right=Cell(x1),bottom=Cell(y1);
        auto hit=[&](unsigned i){const auto& a=areas[i];if(a.x2>=x0&&a.x1<=x1&&a.y2>=y0&&a.y1<=y1)visit(i);};
        for(unsigned j=wide;j;j=entries[j-1].next)hit(entries[j-1].area);
        for(int y=top;y<=bottom;++y)for(int x=left;x<=right;++x)
            for(unsigned j=heads[Slot(x,y)];j;j=entries[j-1].next){
                const auto& e=entries[j-1];if(e.x!=x||e.y!=y)continue;
                const auto& a=areas[e.area];
                if((x==left||x==Cell(a.x1))&&(y==top||y==Cell(a.y1)))hit(e.area);
            }
    }
};
struct Mesh {
    Area* areas=nullptr;unsigned count=0,version=0,subversion=0,bspSize=0,parsedBytes=0;
    unsigned* edges=nullptr;unsigned edgeCount=0,edgeCapacity=0;
    Ladder* ladders=nullptr;unsigned ladderCount=0;
    LadderRef* ladderRefs=nullptr;unsigned ladderRefCount=0,ladderRefCapacity=0;
    LadderLink* ladderLinks=nullptr;unsigned ladderLinkCount=0;
    AreaGrid grid;
    const char* error="No NAV loaded";
    void Clear(){grid.Clear();if(areas)std::free(areas);if(edges)std::free(edges);if(ladders)std::free(ladders);if(ladderRefs)std::free(ladderRefs);if(ladderLinks)std::free(ladderLinks);
        areas=nullptr;edges=nullptr;ladders=nullptr;ladderRefs=nullptr;ladderLinks=nullptr;count=edgeCount=edgeCapacity=ladderCount=ladderRefCount=ladderRefCapacity=ladderLinkCount=0;parsedBytes=0;}
    bool ReserveLadderRefs(unsigned needed){
        if(needed<=ladderRefCapacity)return true;if(needed>MaxEdges/3)return false;unsigned cap=ladderRefCapacity?ladderRefCapacity:64;
        while(cap<needed)cap=cap>MaxEdges/6?MaxEdges/3:cap*2;
        auto next=(LadderRef*)(ladderRefs?std::realloc(ladderRefs,cap*sizeof(LadderRef)):std::malloc(cap*sizeof(LadderRef)));
        if(!next)return false;ladderRefs=next;ladderRefCapacity=cap;return true;
    }
    static unsigned Lookup(const unsigned* slots,unsigned cap,const Area* list,unsigned id){unsigned at=(id*2654435761u)&(cap-1);for(unsigned probes=0;probes<256&&slots[at];++probes){if(list[slots[at]-1].id==id)return slots[at]-1;at=(at+1)&(cap-1);}return Invalid;}
    bool ReserveEdges(unsigned needed){
        if(needed<=edgeCapacity)return true;if(needed>MaxEdges)return false;unsigned capacity=edgeCapacity?edgeCapacity:1024;
        while(capacity<needed)capacity=capacity>MaxEdges/2?MaxEdges:capacity*2;
        auto next=(unsigned*)(edges?std::realloc(edges,capacity*4):std::malloc(capacity*4));
        if(!next)return false;edges=next;edgeCapacity=capacity;return true;
    }
    bool Fail(const char* why){Clear();error=why;return false;}

};
inline float Height(const Area& a,float x,float y){
    float u=a.x2-a.x1>.01f?Limit((x-a.x1)/(a.x2-a.x1),0.f,1.f):0;
    float v=a.y2-a.y1>.01f?Limit((y-a.y1)/(a.y2-a.y1),0.f,1.f):0;
    return (a.z1+(a.zNE-a.z1)*u)*(1-v)+(a.zSW+(a.z2-a.zSW)*u)*v;
}
template<class Allowed> inline unsigned Locate(const Mesh& mesh,Vec p,float range,float& answer,Allowed allowed){
    unsigned under=Invalid,nearbyArea=Invalid;float top=-1e20f,best=1e20f;answer=p.z;float nearby=p.z;
    mesh.grid.Query(mesh.areas,mesh.count,p.x-range,p.y-range,p.x+range,p.y+range,[&](unsigned i){
        const auto& a=mesh.areas[i];if(!allowed(a))return;
        float x=Limit(p.x,a.x1,a.x2),y=Limit(p.y,a.y1,a.y2),z=Height(a,x,y);
        if(z>p.z+5||z<p.z-180)return;
        float dx=x-p.x,dy=y-p.y,dz=z-p.z,flat=dx*dx+dy*dy;
        if(flat==0&&(z>top||(z==top&&i<under))){top=z;under=i;}
        if(flat<=range*range){float score=flat+dz*dz*2;if(score<best||(score==best&&i<nearbyArea)){best=score;nearbyArea=i;nearby=z;}}
    });
    if(under!=Invalid){answer=top;return under;}answer=nearby;return nearbyArea;
}
inline bool FindGround(const Mesh& mesh,Vec p,float& answer,unsigned* area=nullptr){
    unsigned i=Locate(mesh,p,96,answer,[](const Area&){return true;});if(area)*area=i;return i!=Invalid;
}
inline float Ground(const Mesh& mesh,Vec p){float z;FindGround(mesh,p,z);return z;}
struct FloorTracker {
    bool valid=false;float z=0;Vec previous{};unsigned area=Invalid;
    void Reset(){valid=false;area=Invalid;}
    float Update(const Mesh& mesh,Vec p){
        Vec d=p-previous;float candidate;
        if(FindGround(mesh,p,candidate,&area))z=candidate;
        else if(!valid||d.Dot(d)>600*600||p.z<z-48||p.z>z+180)z=p.z;
        previous=p;valid=true;return z;
    }
};
}
