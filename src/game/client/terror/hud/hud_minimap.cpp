// SPDX-License-Identifier: GPL-3.0-only
// L4D2 Reborn contributors. GPLv3 section 7(b) applies only to authorized
// Reborn contributions. See NOTICE in the repository root.
#include "minimap/map.h"
#include "cbase.h"
#include "hud.h"
#include "hudelement.h"
#include "hud_macros.h"
#include "iclientmode.h"
#include "clientterrorplayer.h"
#include "filesystem.h"
#include "vgui/isurface.h"
#include "vgui/iinput.h"
#include "vgui_controls/panel.h"
#include "minimap_ink.h"
#include "tier0/memdbgon.h"

namespace {
#define MAP_CVAR(name, value, lo, hi) static ConVar mm_##name("cl_minimap_" #name, #value, FCVAR_ARCHIVE, "Minimap " #name, true, lo, true, hi)
MAP_CVAR(enable,1,0,1);
MAP_CVAR(default_m,1,0,1);
MAP_CVAR(size,303,120,520);
MAP_CVAR(range,1667,400,4000);
MAP_CVAR(x,0,0,100);
MAP_CVAR(y,0,0,100);
MAP_CVAR(opacity,60,10,100);
MAP_CVAR(rotate,1,0,1);
MAP_CVAR(teammates,1,0,1);
MAP_CVAR(route,1,0,1);
MAP_CVAR(round,1,0,1);
#undef MAP_CVAR
}

class CHudMinimap : public vgui::Panel, public CHudElement
{
    DECLARE_CLASS_SIMPLE(CHudMinimap, vgui::Panel);
    minimap::Map map;
    radar_ink::Rim rim;
    // Two vertices per point for the return stroke of VGUI's closed polyline.
    int pathX[2*minimap::RouteLine::capacity],pathY[2*minimap::RouteLine::capacity];
    int terrain=-1,atlas=-1;
    bool expanded=false;
    FileHandle_t file=FILESYSTEM_INVALID_HANDLE;
    unsigned offset=0;
    void CloseFile(){
        if(file!=FILESYSTEM_INVALID_HANDLE) filesystem->Close(file);
        file=FILESYSTEM_INVALID_HANDLE;
        offset=0;
    }
    bool Load(){
        using Result=minimap::Map::Result;
        if(map.state==Result::Failed) return false;
        if(map.state==Result::Idle){
            if(!file){
                const char* level=engine->GetLevelNameShort();
                if(!level || !*level || V_strstr(level,"..") || strchr(level,':')) return false;
                char path[MAX_PATH];
                V_snprintf(path,sizeof(path),"maps/%s.nav",level);
                file=filesystem->Open(path,"rb","GAME");
                unsigned n=file?filesystem->Size(file):0;
                if(n<32 || n>minimap::nav::MaxBytes){
                    CloseFile();
                    map.state=Result::Failed;
                    return false;
                }
                map.bytes.resize(n);
            }
            int chunk=MIN(256u*1024u,unsigned(map.bytes.size())-offset);
            if(filesystem->Read(map.bytes.data()+offset,chunk,file)!=chunk){
                CloseFile();
                map.Clear();
                map.state=Result::Failed;
                return false;
            }
            offset+=chunk;
            if(offset<map.bytes.size()) return false;
            CloseFile();
        }
        return map.Advance();
    }
public:
    CHudMinimap(const char* name):BaseClass(nullptr,"CHudMinimap"),CHudElement(name){
        SetParent(GetClientMode()->GetViewport());
        SetPaintBackgroundEnabled(false);
        SetMouseInputEnabled(false);
        SetKeyBoardInputEnabled(false);
        SetHiddenBits(HIDEHUD_PLAYERDEAD | HIDEHUD_HEALTH);
        SetBounds(0,0,ScreenWidth(),ScreenHeight());
    }
    void LevelInit() override {
        if(mm_enable.GetBool()) Load();
    }
    bool Toggle(){
        auto* p=C_TerrorPlayer::GetLocalTerrorPlayer();
        if(!p || !p->IsAlive() || p->GetTeamNumber()!=TEAM_SURVIVOR) return false;
        expanded=!expanded;
        SetZPos(expanded?100:0);
        if(expanded) MoveToFront();
        return true;
    }
    void LevelShutdown() override {
        CloseFile();
        map.Clear();
        rim.Release();
        if(terrain!=-1) vgui::surface()->DestroyTextureID(terrain);
        if(atlas!=-1) vgui::surface()->DestroyTextureID(atlas);
        terrain=atlas=-1;
        expanded=false;
    }
    void VidInit() override {
        SetBounds(0,0,ScreenWidth(),ScreenHeight());
        map.tile.range=map.overview.range=0;
    }
    bool ShouldDraw() override {
        auto* player=C_TerrorPlayer::GetLocalTerrorPlayer();
        if(!player || player->GetTeamNumber()!=TEAM_SURVIVOR || !player->IsAlive()){
            expanded=false;
            return false;
        }
        return (expanded || mm_enable.GetBool()) && CHudElement::ShouldDraw();
    }
    void Paint() override;
};
DECLARE_HUDELEMENT(CHudMinimap);

static bool ToggleMap(){
    auto* panel=static_cast<CHudMinimap*>(GetHud().FindElement("CHudMinimap"));
    return panel && panel->Toggle();
}
CON_COMMAND(toggle_fullmap,"Toggle the full-screen navigation map"){
    ToggleMap();
}
bool HandleMinimapKey(int down,ButtonCode_t key,const char* binding){
    // Keep custom bindings intact. Shift+M still selects the team.
    if(!down || key!=KEY_M || !mm_default_m.GetBool() || !mm_enable.GetBool() || !binding ||
       Q_stricmp(binding,"chooseteam") || engine->Key_LookupBinding("toggle_fullmap") ||
       vgui::input()->IsKeyDown(KEY_LSHIFT) || vgui::input()->IsKeyDown(KEY_RSHIFT)) return false;
    return ToggleMap();
}

void CHudMinimap::Paint(){
    auto* player=C_TerrorPlayer::GetLocalTerrorPlayer();
    if(!player) return;
    if(!Load()){
        if(map.state==minimap::Map::Result::Failed && expanded){ expanded=false; SetZPos(0); }
        // Create the border during incremental loading to avoid two texture
        // allocations on the first frame that displays terrain.
        if(map.state!=minimap::Map::Result::Failed && (file || map.mesh.count || !map.bytes.empty()))
            rim.Prepare(MIN(mm_size.GetInt(),MIN(GetWide(),GetTall()))/2,mm_round.GetBool());
        return;
    }
    const Vector& pos=player->GetAbsOrigin();
    minimap::Vec p{pos.x,pos.y,pos.z};
    float ground=map.floor.Update(map.mesh,p);
    if(mm_route.GetBool() || expanded) map.Navigate(p);
    auto* s=vgui::surface();
    float range=mm_range.GetFloat();
    auto focus=minimap::Vec{p.x,p.y,ground};
    auto& tile=expanded?map.overview:map.tile;
    int& texture=expanded?atlas:terrain;
    if(expanded){
        map.Overview(ground);
        focus=map.midpoint;
        range=map.extent;
    }
    if(tile.Update(map.mesh,focus,expanded?map.AtlasRadius():range,expanded)){
        if(texture==-1) texture=s->CreateNewTextureID(true);
        s->DrawSetTextureRGBA(texture,reinterpret_cast<const unsigned char*>(tile.pixels.data()),
                              tile.side,tile.side);
    }
    int w=GetWide(),h=GetTall();
    int size=MIN(mm_size.GetInt(),MIN(w,h));
    int mapAlpha=mm_opacity.GetInt()*255/100;
    if(expanded){
        size=minimap::OverviewSide(w,h);
        // Keep the full-map backdrop at the same user-controlled opacity as
        // the NAV texture. A fixed backdrop made the map look opaque even
        // when cl_minimap_opacity was lowered.
        s->DrawSetColor(5,9,12,mapAlpha*184/255);
        s->DrawFilledRect(0,0,w,h);
    }
    if(size<32) return;
    float r=float(size/2);
    Vector2D center(r+(w-size)*mm_x.GetFloat()*.01f,r+(h-size)*mm_y.GetFloat()*.01f);
    if(expanded) center.Init(w*.5f,(h-h/7)*.5f);
    center.x=roundf(center.x); center.y=roundf(center.y);
    r-=3;
    QAngle view;
    engine->GetViewAngles(view);
    float yaw=DEG2RAD(view.y);
    float angle=expanded?map.heading:(mm_rotate.GetBool()?yaw:DEG2RAD(90.f));
    float sn=sinf(angle),cs=cosf(angle);
    auto project=[&](float x,float y){
        float dx=(x-focus.x)*r/range,dy=(y-focus.y)*r/range;
        return Vector2D(sn*dx-cs*dy,-cs*dx-sn*dy);
    };
    bool round=!expanded && mm_round.GetBool();
    vgui::Vertex_t polygon[64];
    int n=expanded?4:64;
    for(int i=0;i<n;++i){
        auto point=radar_ink::Perimeter(i,round);
        float x=point.x,y=point.y;
        if(expanded){x=(i==0||i==3)?-1.f:1.f; y=i<2?-1.f:1.f;}
        float scale=expanded?range/(4*tile.range):.25f;
        polygon[i].Init(center+Vector2D(x*r,y*r),Vector2D(
            tile.U(focus.x)+(sn*x-cs*y)*scale,tile.V(focus.y)+(cs*x+sn*y)*scale));
    }
    // The full map and the HUD minimap share one opacity setting. The full
    // map's separate backdrop remains an independent readability overlay.
    s->DrawSetColor(255,255,255,mapAlpha);
    s->DrawSetTexture(texture);
    s->DrawTexturedPolygon(n,polygon);
    s->DrawSetTexture(-1);
    using namespace radar_ink;
    if(expanded){
        // Cardinal marker and destination badge stay legible on stacked floors.
        Vector2D north(-cs,-sn), tangent(sn,-cs);
        auto compass=center+north*((r-16)/MAX(fabsf(cs),fabsf(sn)));
        Triangle(compass-tangent*6-north*6,compass+north*8,compass+tangent*6-north*6,Color(255,96,75,255));
        if(mm_route.GetBool() && map.route.state==minimap::guidance::State::Route && map.route.routeCount){
            auto q=minimap::guidance::Center(map.mesh.areas[map.route.route[map.route.routeCount-1]]);
            auto end=center+project(q.x,q.y);
            Disk(end,9,Color(12,17,19,255));
            Disk(end,7,Color(255,208,89,255));
            Disk(end,4,Color(12,17,19,255));
        }
        s->DrawSetColor(179,205,208,255);
        s->DrawOutlinedRect(center.x-r,center.y-r,center.x+r,center.y+r);
    }else rim.Draw(center,size/2,round);
    if(round){
        for(int i=0;i<12;++i){
            float a=i*(M_PI_F/6);
            Vector2D tick(cosf(a),sinf(a));
            Stroke(center+tick*(r-(i%3?3:7)),center+tick*r,i%3?.65f:1.2f,Color(215,233,232,190));
        }
        Vector2D north(-cs,-sn),tangent(sn,-cs);
        auto base=center+north*(r-10);
        Triangle(base-tangent*4,center+north*(r-1),base+tangent*4,Color(255,94,81,255));
    }
    Vector2D dir(sinf(angle-yaw),-cosf(angle-yaw)),side(-dir.y,dir.x);
    Vector2D origin=center+project(p.x,p.y);
    if(!expanded) Triangle(center,center+(dir-side*.72f)*(r*.49f),center+(dir+side*.72f)*(r*.49f),Color(201,236,255,30));
    auto inside=[&](Vector2D v){
        if(expanded) return fabsf(v.x)<r && fabsf(v.y)<r;
        if(round) return v.LengthSqr()<(r-8)*(r-8);
        float x=MAX(0.f,fabsf(v.x)-r*.84f),y=MAX(0.f,fabsf(v.y)-r*.84f);
        float corner=r*.16f-8;
        return x*x+y*y<corner*corner;
    };
    if(mm_route.GetBool() && map.route.state==minimap::guidance::State::Route){
        map.line.Update(map.mesh,map.route);
        int count=1;
        pathX[0]=int(origin.x); pathY[0]=int(origin.y);
        Vector2D previous=origin-center;
        for(unsigned i=0;i<map.line.count && (expanded || i<256);++i){
            const auto& q=map.line.points[i];
            auto v=project(q.x,q.y);
            // A long straight run can leave the tile in a single step.
            bool clipped=!inside(v);
            if(clipped){
                Vector2D outside=v;
                v=previous;
                for(int k=0;k<12;++k){
                    Vector2D mid=(outside+v)*.5f;
                    if(inside(mid)) v=mid; else outside=mid;
                }
            }
            if((v-previous).LengthSqr()<1.f){
                if(clipped) break;
                continue;
            }
            pathX[count]=int(center.x+v.x); pathY[count]=int(center.y+v.y);
            ++count;
            previous=v;
            if(clipped) break;
        }
        if(count>1){
            // Offset the return stroke rather than drawing each segment twice.
            int n=count;
            for(int j=n-1;j>=0;--j){
                pathX[count]=pathX[j]+1;
                pathY[count++]=pathY[j];
            }
            s->DrawSetColor(255,208,89,255);
            s->DrawPolyLine(pathX,pathY,count);
            for(int j=0;j<count;++j) ++pathY[j];
            s->DrawPolyLine(pathX,pathY,count);
        }
    }
    if(mm_teammates.GetBool()){
        for(int i=1;i<=gpGlobals->maxClients;i++){
            auto* mate=UTIL_PlayerByIndex(i);
            if(!mate || mate==player || mate->IsDormant() || !mate->IsAlive() ||
               mate->GetTeamNumber()!=player->GetTeamNumber()) continue;
            const Vector& q=mate->GetAbsOrigin();
            auto v=project(q.x,q.y);
            if(!inside(v)) continue;
            auto pt=center+v;
            Mate(pt,clamp(r*.042f,3.5f,6.f),i,q.z-ground);
            if(ToTerrorPlayer(mate)->IsIncapacitated()){
                Disk(pt,6,Color(201,49,44,255));
                s->DrawSetColor(255,255,255,255);
                s->DrawFilledRect(pt.x-4,pt.y-1,pt.x+4,pt.y+1);
                s->DrawFilledRect(pt.x-1,pt.y-4,pt.x+1,pt.y+4);
            }
        }
    }
    Player(origin,dir,clamp(r*.083f,8.f,14.f));
}
