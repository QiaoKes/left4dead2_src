// SPDX-License-Identifier: GPL-3.0-only
// L4D2 Reborn contributors. GPLv3 section 7(b) applies only to authorized
// Reborn contributions. See NOTICE in the repository root.
#pragma once
#include <cmath>
#include <cstdlib>
#include <algorithm>
#include <vector>
#include <cstdint>

namespace minimap {
struct Vec {
    float x=0, y=0, z=0;
    Vec operator+(Vec b) const { return {x+b.x,y+b.y,z+b.z}; }
    Vec operator-(Vec b) const { return {x-b.x,y-b.y,z-b.z}; }
    Vec operator*(float a) const { return {x*a,y*a,z*a}; }
    float Dot(Vec b) const { return x*b.x+y*b.y+z*b.z; }
};
template<class T> inline T Limit(T v,T lo,T hi) { return v<lo?lo:v>hi?hi:v; }
inline bool Finite(float f) { return std::isfinite(f); }
#include "nav.h"
#include "nav_incremental.h"
#include "guidance.h"

// The north-up cache stores the union of the NAV rectangles on each floor.
// Geometry and edge shading run only on a tile miss. Turning just changes UVs.
struct Tile {
    static constexpr int side=512;
    Vec origin{};
    float range=0;
    bool atlas=false;
    std::vector<uint32_t> pixels;
    std::vector<uint8_t> layers;
    float U(float x) const { return .5f+(x-origin.x)/(4*range); }
    float V(float y) const { return .5f-(y-origin.y)/(4*range); }
    bool Update(const nav::Mesh& mesh,Vec at,float radius,bool whole=false) {
        auto delta=at-origin;
        if (radius==range && whole==atlas && std::abs(delta.z)<38 &&
            std::abs(delta.x)<radius*.48f && std::abs(delta.y)<radius*.48f) return false;
        range=radius;
        origin=at;
        atlas=whole;
        pixels.resize(side*side);
        layers.assign(side*side,0);
        // Restrict the shading pass to occupied spans. Composition by maximum
        // layer guarantees that overlapping floors cannot hide the current one.
        int left[side],right[side]{};
        std::fill_n(left,side,side);
        auto pixel=[](float t){ return Limit(int(t*side+.5f),0,side); };
        auto raster=[&](unsigned i){
            const auto& a=mesh.areas[i];
            float dz=std::abs(guidance::Center(a).z-at.z);
            if(!whole && dz>140) return;
            uint8_t layer=dz<54?3:dz<=140?2:1;
            int l=pixel(U(a.x1)),r=pixel(U(a.x2)),t=pixel(V(a.y2)),b=pixel(V(a.y1));
            if(whole){if(l==r && r<side) ++r; if(t==b && b<side) ++b;}
            for(int y=t;y<b;++y) {
                left[y]=(std::min)(left[y],l);
                right[y]=(std::max)(right[y],r);
                auto row=layers.data()+y*side;
                if(layer==3) std::fill(row+l,row+r,layer);
                else for(int x=l;x<r;++x) row[x]=(std::max)(layer,row[x]);
            }
        };
        // An atlas includes all areas. Avoid traversing empty grid cells and
        // revisiting hash buckets on very large third-party maps.
        if(whole) for(unsigned i=0;i<mesh.count;++i) raster(i);
        else mesh.grid.Query(mesh.areas,mesh.count,at.x-2*range,at.y-2*range,
                             at.x+2*range,at.y+2*range,raster);
        for(int y=0;y<side;++y){
            auto row=pixels.data()+y*side;
            const auto* mask=layers.data()+y*side;
            // RGBA8888, least significant byte first. The background is a
            // quiet blue-black, while NAV is the readable subject of the map.
            // Lower floors stay muted and the current floor gets the strongest
            // contrast. This describes walkable space consistently even when a
            // third-party map has no overview texture or reliable wall data.
            uint32_t light=((side-1-y)*12/side);
            // Keep the background opaque. NAV layers use their own alpha so
            // the map remains readable without turning every walkable block
            // into a solid slab over the game view.
            auto rgba=[](unsigned r,unsigned g,unsigned b,unsigned a){
                return r|(g<<8)|(b<<16)|(a<<24);
            };
            uint32_t colors[]={rgba(15+light,22+light,31+light,255),
                               rgba(43+light,59+light,76+light,112),
                               rgba(65+light,84+light,104+light,144),
                               rgba(112+light,139+light,164+light,176)};
            std::fill_n(row,side,colors[0]);
            for(int x=left[y];x<right[y];++x){
                int layer=mask[x];
                if(!layer) continue;
                if(layer!=3 || x<2 || y<2 || x>=side-2 || y>=side-2){
                    row[x]=colors[layer];
                    continue;
                }
                // A narrow bright contour fades inwards. Sample the original
                // mask in every direction, never the colors written earlier.
                const auto* p=mask+x;
                const int exposed=(p[-1]!=3)+(p[1]!=3)+(p[-side]!=3)+(p[side]!=3);
                if(exposed)
                    row[x]=exposed==1?rgba(205,228,245,255):rgba(170,205,228,255);
                else if(p[-2]!=3 || p[2]!=3 || p[-2*side]!=3 || p[2*side]!=3 ||
                        p[-side-1]!=3 || p[-side+1]!=3 || p[side-1]!=3 || p[side+1]!=3)
                    row[x]=rgba(132+light,164+light,190+light,255);
                else row[x]=colors[3];
            }
        }
        return true;
    }
};

// Cache the drawing path independently of the graph search. A point can slide
// along its portal, but must remain in both adjacent NAV rectangles. Thus each
// leg still lies inside the intervening convex area, even at a narrow corner.
struct RouteLine {
    static constexpr unsigned capacity=2*guidance::MaxRoute;
    Vec points[capacity]{};
    unsigned count=0,serial=0;
    void Append(Vec p){
        if(count>=2){
            Vec a=points[count-1]-points[count-2],b=p-points[count-1];
            if(a.x*b.y==a.y*b.x && a.x*b.x+a.y*b.y>0){
                points[count-1]=p;
                return;
            }
        }
        points[count++]=p;
    }
    void Update(const nav::Mesh& mesh,const guidance::Navigator& path){
        if(path.state!=guidance::State::Route || path.routeCount<2){
            count=0;
            return;
        }
        if(count && serial==path.serial) return;
        serial=path.serial;
        count=0;
        auto edgeAt=[&](unsigned i)->const guidance::BackLink&{
            return path.links[path.nodes[path.route[i]].edge];
        };
        Vec previous=guidance::Center(mesh.areas[path.route[0]]);
        for(unsigned i=0;i+1<path.routeCount;++i){
            const auto& a=mesh.areas[path.route[i]];
            const auto& b=mesh.areas[path.route[i+1]];
            const auto& edge=edgeAt(i);
            if(edge.ladder<mesh.ladderCount){
                const auto& ladder=mesh.ladders[edge.ladder];
                Append(edge.down?ladder.top:ladder.bottom);
                previous=edge.down?ladder.bottom:ladder.top;
                Append(previous);
                continue;
            }
            Vec portal=guidance::Portal(a,b,edge.direction);
            if(!edge.unusual){
                auto next=guidance::Center(b);
                if(i+2<path.routeCount && edgeAt(i+1).ladder==nav::Invalid)
                    next=guidance::Portal(b,mesh.areas[path.route[i+2]],edgeAt(i+1).direction);
                // Interpolate the line between surrounding portals, with up
                // to eight world units of clearance from either door jamb.
                auto slide=[](float lo,float hi,float start,float end,float t,float mid){
                    if(hi<=lo || t<=0 || t>=1) return mid;
                    float inset=nav::Min(8.f,(hi-lo)*.5f);
                    return Limit(start+(end-start)*t,lo+inset,hi-inset);
                };
                if((edge.direction==0 || edge.direction==2) && next.y!=previous.y)
                    portal.x=slide(nav::Max(a.x1,b.x1),nav::Min(a.x2,b.x2),previous.x,next.x,
                                   (portal.y-previous.y)/(next.y-previous.y),portal.x);
                if((edge.direction==1 || edge.direction==3) && next.x!=previous.x)
                    portal.y=slide(nav::Max(a.y1,b.y1),nav::Min(a.y2,b.y2),previous.y,next.y,
                                   (portal.x-previous.x)/(next.x-previous.x),portal.y);
            }
            Append(portal);
            previous=portal;
        }
        Append(guidance::Center(mesh.areas[path.route[path.routeCount-1]]));
    }
};
// Reserve the lower HUD strip for health bars and survivor portraits.
inline int OverviewSide(int width,int height){
    return (std::min)(width,height-height/7)-32;
}

struct Map {
    nav::Mesh mesh;
    nav::ParseJob parser;
    guidance::Navigator route;
    nav::FloorTracker floor;
    RouteLine line;
    Tile tile,overview;
    Vec midpoint{};
    static constexpr float north=1.57079632679f;
    float extent=0,heading=north;
    bool headingLocked=false;
    using Result=nav::ParseJob::Result;
    Result state=Result::Idle;
    std::vector<unsigned char> bytes;
    Map()=default;
    Map(const Map&)=delete;
    ~Map(){ Clear(); }
    void Clear(){
        parser.Cancel();
        route.Clear();
        mesh.Clear();
        floor.Reset();
        line.count=0;
        tile.range=overview.range=extent=0;
        heading=north;
        headingLocked=false;
        bytes.clear();
        bytes.shrink_to_fit();
        state=Result::Idle;
    }
    bool Advance(){
        if(state==Result::Idle) state=parser.Begin(mesh,bytes.data(),unsigned(bytes.size()));
        if(state==Result::Working) state=parser.Step(384,8192);
        if(state!=Result::Working && !bytes.empty()){
            bytes.clear();
            bytes.shrink_to_fit();
        }
        if(state!=Result::Ready) return false;
        return mesh.grid.ready || mesh.grid.failed || mesh.grid.Step(mesh.areas,mesh.count,512);
    }
    // Lock to the first resolved pair of NAV goals. Walking, turning or
    // changing the nearest door must never rotate an already oriented atlas.
    void ResolveHeading(){
        if(headingLocked || !route.prepared || route.selected<0 ||
           unsigned(route.selected)>=route.goalCount || !route.routeCount) return;
        auto& end=route.goals[route.selected];
        if(end.start) return;
        Vec start=route.startHint;
        bool known=route.startHintDistance<1e30f;
        for(unsigned i=0;i<route.goalCount;++i){
            if(route.goals[i].start){
                start=route.goals[i].position;
                known=true;
                break;
            }
        }
        if(!known) return;
        headingLocked=true;
        Vec d=end.position-start;
        // Stacked or nearly coincident safe rooms have no reliable bearing.
        if(d.x*d.x+d.y*d.y<256.f*256.f) return;
        // A quarter turn keeps the NAV grid square and the exit forward.
        if(std::abs(d.x)>std::abs(d.y)) heading=d.x>0?0.f:2*north;
        else heading=d.y>0?north:-north;
    }
    float AtlasRadius() const { return extent*.5f; }
    void Overview(float z){
        ResolveHeading();
        // The same world-space square fits all four orientations.
        if(!extent && mesh.count){
            float left=1e30f,right=-1e30f,bottom=1e30f,top=-1e30f;
            for(unsigned i=0;i<mesh.count;++i){
                const auto& a=mesh.areas[i];
                left=nav::Min(left,a.x1); right=nav::Max(right,a.x2);
                bottom=nav::Min(bottom,a.y1); top=nav::Max(top,a.y2);
            }
            midpoint={(left+right)*.5f,(bottom+top)*.5f,z};
            extent=nav::Max(128.f,.55f*nav::Max(right-left,top-bottom));
        }
        midpoint.z=z;
    }
    void Navigate(Vec p){
        if(!route.prepared){
            if(!route.preparePhase && !route.BeginPrepare(mesh,p)) return;
            if(!route.PrepareStep(mesh,512)) return;
            // Some chapters (including Streets) have checkpoints but no
            // PlayerStart flag. The initial spawn can be above the NAV floor.
            if(route.findStart && route.startGoal<0 && route.goalCount>1 &&
               route.startHintDistance>=1e30f && route.nodes){
                unsigned area=route.GoalNear(mesh,route.prepareAnchor,guidance::Checkpoint);
                if(area<mesh.count){
                    route.startGoal=route.nodes[area].group;
                    route.goals[route.startGoal].start=true;
                }
            }
            route.Select(0);
        }
        if(route.selected<0) return;
        if(route.building) route.Step(mesh,2048);
        if(route.source!=floor.area) route.Begin(mesh,p,floor.area);
    }
};
}
