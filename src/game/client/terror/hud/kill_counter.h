// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "combat_counter.h"
#include "clientterrorplayer.h"

namespace combat_hud {
namespace {
ConVar counterVisible("cl_killmarker_counter","0",FCVAR_ARCHIVE,"Show campaign kill counts",true,0,true,1);
ConVar counterY("cl_killmarker_counter_y","12",FCVAR_ARCHIVE,"Counter height above bottom (% of viewport)",true,5,true,40);
ConVar counterScale("cl_killmarker_counter_scale","100",FCVAR_ARCHIVE,"Counter size (%)",true,60,true,160);
}

// One per HUD slot. The server owns the counts, including attribution for
// indirect kills. Never count a Tank event on top of its player death.
class KillCounter {
    static KillStats Read(C_TerrorPlayer *player,bool mission){
        auto count=[&](ZombieClassType type){
            int n=mission?player->GetMissionZombieKillsByType(type):player->GetCheckpointZombieKillsByType(type);
            return MAX(0,n);
        };
        return {count(ZOMBIE_NORMAL),count(ZOMBIE_SMOKER)+count(ZOMBIE_BOOMER)+count(ZOMBIE_HUNTER)
                +count(ZOMBIE_SPITTER)+count(ZOMBIE_JOCKEY)+count(ZOMBIE_CHARGER),
                count(ZOMBIE_TANK),count(ZOMBIE_WITCH)};
    }
    CounterArt art;
    CHandle<C_TerrorPlayer> subject;
    int owner=0,previousWitches=0,chapterWitches=0;
    int lastWitch=-1;
    float lastWitchAt=-1;
    bool transitioning=false,finale=false,showing=false;
    CampaignKills campaign;
    int previous[3]{};
    float changedAt[3]{};

    void ResetChapter(){
        chapterWitches=0;
        lastWitch=-1;
        lastWitchAt=-1;
        showing=false;
        campaign.Restart();
        subject=nullptr;
    }
    void Bind(C_TerrorPlayer *p){
        if(owner>0 && subject.Get()==p) return;
        int user=p->GetUserID();
        if(owner!=user){
            ResetChapter();
            previousWitches=0;
            owner=user;
        }
        subject=p;
    }
public:
    bool Enabled() const { return counterVisible.GetBool(); }
    void LevelShutdown(){
        // Only carry confirmed classifications over an actual transition.
        if(transitioning) previousWitches+=chapterWitches;
        else previousWitches=owner=0;
        transitioning=finale=false;
        ResetChapter();
    }
    void LevelInit(){
        transitioning=finale=false;
        ResetChapter();
    }
    void Event(IGameEvent *event){
        const char *name=event->GetName();
        if(FStrEq(name,"round_start")){
            transitioning=finale=false;
            ResetChapter();
        }else if(FStrEq(name,"map_transition")){
            transitioning=true;
        }else if(FStrEq(name,"finale_win")){
            finale=true;
        }else if(FStrEq(name,"player_disconnect") && event->GetInt("userid")==owner){
            owner=previousWitches=0;
            ResetChapter();
        }else if(FStrEq(name,"witch_killed")){
            // Classify even when the menu is open or the display is disabled.
            // This event is the only correction unavailable in the arrays.
            auto *p=C_TerrorPlayer::GetLocalTerrorPlayer();
            if(!p || p->GetTeamNumber()!=TEAM_SURVIVOR || engine->IsPlayingDemo()) return;
            Bind(p);
            int entity=event->GetInt("witchid");
            if(owner<=0 || event->GetInt("userid")!=owner || entity<=0) return;
            float now=gpGlobals->curtime;
            if(entity==lastWitch && now>=lastWitchAt && now-lastWitchAt<.5f) return;
            ++chapterWitches;
            lastWitch=entity;
            lastWitchAt=now;
        }
    }
    void Paint(C_TerrorPlayer *p,int w,int h,int alpha,bool motion){
        if(!Enabled() || alpha<=0 || !p || w<160 || h<120) return;
        Bind(p);
        if(owner<=0) return;
        KillTotals total=campaign.Read(Read(p,true),Read(p,false),previousWitches,chapterWitches,transitioning || finale);
        const int values[]={total.common,total.special,total.boss};
        const float now=gpGlobals->curtime;
        float pulse[3]{};
        for(int i=0;i<3;++i){
            if(!showing || values[i]<previous[i]) changedAt[i]=now-1.f;
            else if(values[i]>previous[i]) changedAt[i]=now;
            previous[i]=values[i];
            float t=(now-changedAt[i])/.24f;
            if(motion && t>=0 && t<1) pulse[i]=6.75f*t*(1-t)*(1-t);
        }
        showing=true;
        int scale=MIN(counterScale.GetInt(),int(108000.f*w/(h*390.f)));
        art.Paint(vgui::surface(),w/2,h-(h*counterY.GetInt()+50)/100,h,scale,alpha,total,pulse);
    }
};
}
