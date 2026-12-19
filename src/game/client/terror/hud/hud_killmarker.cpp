// SPDX-License-Identifier: GPL-3.0-only
#include "cbase.h"
#include "hud.h"
#include "hudelement.h"
#include "hud_macros.h"
#include "iclientmode.h"
#include "clientterrorplayer.h"
#include "clientterrorplayerresource.h"
#include "terrorclientmode.h"
#include "filesystem.h"
#include "engine/ienginesound.h"
#include "c_recipientfilter.h"
#include "vgui/isurface.h"
#include "vgui_controls/panel.h"
#include "combat_hud_surface.h"
#include "combat_ribbon.h"
#include "combat_sounds.h"
#include "damage_popups.h"
#include "kill_counter.h"
#include "tier0/memdbgon.h"

extern ConVar gameui_ingame_menu_active;
namespace {
ConVar enabled("cl_killmarker_enable","1",FCVAR_ARCHIVE,"Show confirmed kills",true,0,true,1);
ConVar headshots("cl_killmarker_headshot","1",FCVAR_ARCHIVE,"Distinguish headshots",true,0,true,1);
ConVar audioCue("cl_killmarker_sound","1",FCVAR_ARCHIVE,"Play a local kill sound",true,0,true,1);
ConVar commonKillCue("cl_killmarker_common_sound","1",FCVAR_ARCHIVE,"Play kill sounds for common infected, including headshots",true,0,true,1);
ConVar hitMarker("cl_killmarker_hit","1",FCVAR_ARCHIVE,"Show confirmed nonlethal damage",true,0,true,1);
ConVar hitCue("cl_killmarker_hitsound","1",FCVAR_ARCHIVE,"Play a local hit sound",true,0,true,1);
ConVar cueVolume("cl_killmarker_volume","75",FCVAR_ARCHIVE,"Local feedback volume (%)",true,0,true,100);
ConVar damageMode("cl_killmarker_damage","1",FCVAR_ARCHIVE,"0 off, 1 individual, 2 cumulative",true,0,true,2);
ConVar healthArc("cl_killmarker_health","1",FCVAR_ARCHIVE,"Show health at special infected impacts",true,0,true,1);
ConVar markerSize("cl_killmarker_size","14",FCVAR_ARCHIVE,"Kill marker size at 1080p",true,4,true,48);
ConVar durationMs("cl_killmarker_duration","250",FCVAR_ARCHIVE,"Kill marker duration (ms)",true,100,true,600);
ConVar opacity("cl_killmarker_alpha","255",FCVAR_ARCHIVE,"Kill marker alpha",true,0,true,255);
ConVar markerMotion("cl_killmarker_motion","1",FCVAR_ARCHIVE,"Animate kill feedback",true,0,true,1);
ConVar markerIcons("cl_killmarker_icons","1",FCVAR_ARCHIVE,"Show kill icons",true,0,true,1);
ConVar markerStreak("cl_killmarker_streak","1",FCVAR_ARCHIVE,"Show consecutive kills",true,0,true,1);
ConVar streakY("cl_killmarker_streak_y","65",FCVAR_ARCHIVE,"Streak position from top (% of viewport)",true,combat_hud::RibbonMin,true,combat_hud::RibbonMax);
ConVar streakWindow("cl_killmarker_window","3",FCVAR_ARCHIVE,"Seconds between consecutive kills",true,1,true,5);
ConVar markerScale("cl_killmarker_scale","100",FCVAR_ARCHIVE|FCVAR_HIDDEN,"Legacy kill marker scale (%)",true,60,true,160);

using combat_hud::BurstSeconds;
using combat_hud::packs;

struct SoundBank {
    const char *samples[combat_hud::SlotCount]{};
    int index=-1, variants=1;
    bool rotateKills=false;
    void Load(bool force=false){
        using namespace combat_hud;
        if(!packs || !packs->Count()) return;
        int selected=packs->Selected();
        if(!force && index==selected) return;
        index=selected;
        rotateKills=false;
        variants=1;
        for(int i=0;i<SlotCount;++i){
            samples[i]=packs->Sample(index,i);
            if(!samples[i]){
                if(i==Kill) rotateKills=true;
                if(i!=Hit) samples[i]=samples[FallbackSlot(i)];
                continue;
            }
            if(enginesound) enginesound->PrecacheSound(samples[i],true,true);
            if(i==variants && i<Kill) ++variants;
        }
    }
};
SoundBank bank;
void PlayCue(const char *sample,bool hit,float gain=1.f){
    if(!enginesound || !sample || !*sample || !cueVolume.GetInt()) return;
    // Keep the source sample and native LOUD mixgroup intact. One instance avoids phase-aligned doubling.
    const float volume=cueVolume.GetInt()*.01f*gain;

    if(engine->IsInGame() && C_BasePlayer::GetLocalPlayer()){
        CLocalPlayerFilter filter;
        enginesound->EmitSound(filter,SOUND_FROM_LOCAL_PLAYER,CHAN_AUTO,sample,volume,
                SNDLVL_NONE,0,PITCH_NORM,nullptr,nullptr,nullptr,false);
    }else{
        enginesound->EmitAmbientSound(sample,volume,PITCH_NORM);
    }
    if(combat_hud::DamageDebug())
        Msg("[combat] %s sample=%s volume=%.3f voices=1 guid=%d\n",hit?"hit":"kill",sample,volume,enginesound->GetGuidForLastSoundEmitted());
}
CON_COMMAND(cl_killmarker_packs,"List discovered feedback packs and the active selection"){
    if(!packs) return;
    for(int i=0;i<packs->Count();++i)
        Msg("[combat] pack %c %s (%s)\n",i==packs->Selected()?'*':' ',packs->Id(i),packs->Label(i));
}
CON_COMMAND(cl_killmarker_preview,"Preview hit, kill, headkill, special, specialhead or boss. Omit to cycle."){
    static int previous=-1,step=0;
    bank.Load();
    if(previous!=bank.index){ previous=bank.index; step=0; }
    constexpr int order[]={combat_hud::Hit,combat_hud::Kill,combat_hud::HeadKill,combat_hud::Special,combat_hud::SpecialHead,combat_hud::Boss};
    if(args.ArgC()>1){
        constexpr const char *events[]={"hit","kill","headkill","special","specialhead","boss"};
        static_assert(ARRAYSIZE(events)==ARRAYSIZE(order));
        for(int i=0;i<ARRAYSIZE(order);++i){
            if(!Q_stricmp(args[1],events[i])){
                PlayCue(bank.samples[order[i]],i==0);
                return;
            }
        }
        return;
    }
    PlayCue(bank.samples[order[step]],step==0);
    step=(step+1)%ARRAYSIZE(order);
}

struct KillRun : combat_hud::KillSequence {
    int owner=0;
    int pending=-1;
    bool boss=false;
    // The ordinary infected_death notification has no reliable victim ID.
    // Only suppress duplicates for victims actually identified by UserID.
    struct Death { int user; float time; };
    Death deaths[MAX_PLAYERS+1]{};
    float lastInfected=-1.f;
    int infectedTier=0;

    void Record(float now,int level,bool infected){
        KillSequence::Record(now,level,streakWindow.GetFloat(),durationMs.GetFloat()*.001f);
        pending=MAX(pending,level);
        if(infected){
            lastInfected=now;
            infectedTier=level;
        }
    }
};
}

class CHudKillMarker : public vgui::Panel, public CHudElement {
    DECLARE_CLASS_SIMPLE(CHudKillMarker,vgui::Panel);
    KillRun run;
    combat_hud::FeedbackArt art[5];
    combat_hud::ImpactFeedback impact;
    combat_hud::CounterArt ribbonArt;
    combat_hud::KillCounter counter;
    combat_hud::DamagePopups popups;
    combat_hud::HitGain hitGain;
    float lastBurn=-1.f;
    unsigned nextBody=0;
    bool subscribed=false;

    C_TerrorPlayer* Viewer() {
        if(!enabled.GetBool() || !engine->IsInGame() || engine->IsPlayingDemo() || engine->IsPaused() || gameui_ingame_menu_active.GetBool()) return nullptr;
        auto *p=C_TerrorPlayer::GetLocalTerrorPlayer();
        if(!p || !p->IsAlive() || p->GetTeamNumber()!=TEAM_SURVIVOR || p->IsObserver()
           || p->IsInThirdPersonView() || p->IsInVGuiInputMode()) return nullptr;
        return p;
    }
    void ClearDamage(){
        subscribed=false;
        combat_hud::ReadDamage(GetSplitScreenPlayerSlot(),0,nullptr,0);
    }
    void UpdateFeedback(int local,float now){
        bool hit=false,head=false,lethalHead=false;
        if(hitMarker.GetBool() || hitCue.GetBool() || damageMode.GetInt() || healthArc.GetBool() || combat_hud::DamageDebug()){
            subscribed=true;
            combat_hud::DamageSample hits[64];
            const int count=combat_hud::ReadDamage(GetSplitScreenPlayerSlot(),local,hits,ARRAYSIZE(hits));
            for(int i=0;i<count;++i){
                const auto &s=hits[i];
                if(s.attacker!=local || s.amount<=0) continue;
                popups.Record(s,now,damageMode.GetInt(),healthArc.GetBool());
                if(s.health<=0) lethalHead|=s.head;
                else{
                    if((s.type&DMG_BURN) && !(s.type&(DMG_BULLET|DMG_BUCKSHOT))){
                        if(now-lastBurn<.11f) continue;
                        lastBurn=now;
                    }
                    hit=true;
                    head|=s.head;
                }
                if(combat_hud::DamageDebug())
                    Msg("[combat] HUD tick=%d target=%d dmg=%d hp=%d\n",s.tick,s.victim,s.amount,s.health);
            }
        }
        else if(subscribed) ClearDamage();
        // Resolve all confirmed events once per local client update.
        int kill=run.pending;
        if(kill>=0 && lethalHead && headshots.GetBool()) kill|=1;
        run.pending=-1;
        const int hurt=hit?int(head && headshots.GetBool()):-1;
        const int visual=kill>=0?kill:hitMarker.GetBool()?hurt:-1;
        if(visual>=0) impact.Show(now,visual,kill>=0,durationMs.GetFloat()*.001f);
        const auto [sound,lethal]=combat_hud::SelectCue(hurt,kill,hitCue.GetBool(),audioCue.GetBool(),commonKillCue.GetBool());
        const bool boss=run.boss;
        run.boss=false;
        if(sound>=0 && cueVolume.GetInt()){
            int cue=combat_hud::CueSlotFor(sound,lethal,boss);
            if(cue==combat_hud::Hit || (bank.rotateKills && cue==combat_hud::Kill)) cue=nextBody++%bank.variants;
            PlayCue(bank.samples[cue],!lethal,lethal?1.f:hitGain.Next(now));
        }
    }
public:
    CHudKillMarker(const char *name):BaseClass(nullptr,"CHudKillMarker"),CHudElement(name){
        SetParent(GetClientMode()->GetViewport());
        SetHiddenBits(HIDEHUD_PLAYERDEAD | HIDEHUD_MISCSTATUS);
        SetPaintBackgroundEnabled(false);
        SetMouseInputEnabled(false);
        SetKeyBoardInputEnabled(false);
        SetBounds(0,0,ScreenWidth(),ScreenHeight());
    }
    void Init() override {
        ListenForGameEvent("infected_death");
        listeners[GetSplitScreenPlayerSlot()]=this;
        ListenForGameEvent("player_death");
        ListenForGameEvent("witch_killed");
        ListenForGameEvent("tank_killed");
        ListenForGameEvent("round_start");
        ListenForGameEvent("round_end");
        ListenForGameEvent("map_transition");
        ListenForGameEvent("finale_win");
        ListenForGameEvent("player_disconnect");
    }
    void Reset() override {
        ClearDamage();
        run=KillRun{};
        impact=combat_hud::ImpactFeedback{};
        hitGain={};
        lastBurn=-1.f;
        popups.Reset();
    }
    void LevelInit() override {
        Reset();
        counter.LevelInit();
        if(markerScale.GetInt()!=100){
            markerSize.SetValue(combat_hud::LegacyMarkerSize(markerSize.GetInt(),markerScale.GetInt()));
            markerScale.SetValue(100);
        }
        // Preload the short local samples outside the weapon / paint paths.
        bank.Load(GetSplitScreenPlayerSlot()==0);
    }
    void LevelShutdown() override { Reset(); counter.LevelShutdown(); }
    void VidInit() override { Reset(); SetBounds(0,0,ScreenWidth(),ScreenHeight()); }
    void OnSplitScreenStateChanged() override { VidInit(); }
    void FireGameEvent(IGameEvent *event) override {
        ACTIVE_SPLITSCREEN_PLAYER_GUARD(GetSplitScreenPlayerSlot());
        const char *name=event->GetName();
        counter.Event(event);
        if(FStrEq(name,"round_start") || FStrEq(name,"round_end")){
            Reset();
            return;
        }
        if(FStrEq(name,"map_transition") || FStrEq(name,"finale_win") || FStrEq(name,"player_disconnect")) return;
        auto *p=Viewer();
        if(!p) return;
        const int local=p->GetUserID();
        const float now=gpGlobals->curtime;
        if(local<=0) return;
        if(run.owner!=local || now<run.last){
            Reset();
            run.owner=local;
        }
        if(FStrEq(name,"witch_killed")){
            // WitchDying sends this after infected_death. It confirms a
            // special kill, not an extra kill. 'oneshot' is not a headshot.
            if(event->GetInt("userid")==local && run.lastInfected>=run.burst &&
               now-run.lastInfected<BurstSeconds){
                run.tier=MAX(run.tier,2+run.infectedTier);
                run.pending=MAX(run.pending,2+run.infectedTier);
                run.lastInfected=-1.f;
                run.boss=true;
            }
            return;
        }
        const int attacker=event->GetInt("attacker");
        if(attacker!=local) return;
        const bool infected=FStrEq(name,"infected_death");
        const int user=event->GetInt("userid");
        const int victim=!infected && user>0 && user!=local ? engine->GetPlayerForUserID(user) : 0;
        auto *players=TerrorPlayerResource();
        const bool enemy=victim>0 && victim<=MAX_PLAYERS && players &&
                         players->GetTeam(victim)==TEAM_ZOMBIE;
        if(!combat_hud::Confirm(local,attacker,infected,enemy,event->GetBool("abort"))) return;
        const bool critical=headshots.GetBool() && event->GetBool("headshot");
        if(enemy){
            if(FStrEq(name,"tank_killed")) run.boss=true;
            // A Tank can send tank_killed followed by player_death. Never
            // count incapacitation, and let the second event add precision.
            auto &previous=run.deaths[victim];
            if(previous.user==user && now-previous.time<.5f){
                if(critical && previous.time>=run.burst){
                    run.tier=3;
                    if(run.pending>=2) run.pending=3;
                }
                return;
            }
            previous={user,now};
        }
        run.Record(now,(enemy?2:0)+int(critical),infected);
        if(combat_hud::DamageDebug())
            Msg("[combat] HUD %s attacker=%d tier=%d streak=%d pendingTier=%d\n",
                name,attacker,run.tier,run.count,run.pending);
    }
    inline static CHudKillMarker *listeners[MAX_SPLITSCREEN_PLAYERS]{};
    ~CHudKillMarker() override {
        for(auto &listener:listeners) if(listener==this) listener=nullptr;
    }
    void ClientUpdate(){
        if(engine->IsInGame()) bank.Load();

        auto *p=Viewer();
        if(!p){
            if(run.owner) Reset();
            return;
        }
        const int local=p->GetUserID();
        const float now=gpGlobals->curtime;
        if(local<=0 || local!=run.owner || now<run.last || now<impact.start){
            Reset();
            if(local<=0) return;
            run.owner=local;
        }
        UpdateFeedback(local,now);
    }
    bool ShouldDraw() override {
        if(!run.owner || !Viewer()) return false;
        const float now=gpGlobals->curtime;
        const float age=now-run.last;
        const bool effects=popups.Active(now) || impact.Visible(now);
        if(!CHudElement::ShouldDraw()) return false;
        return effects || counter.Enabled() || (run.count && age<streakWindow.GetFloat() &&
            (markerIcons.GetBool() || markerStreak.GetBool()));
    }
    void Paint() override {
        auto *p=Viewer();
        if(!p || p->GetUserID()!=run.owner || !CHudElement::ShouldDraw()) return;
        const float now=gpGlobals->curtime, age=now-run.last;
        const int level=headshots.GetBool()?run.tier:(run.tier&2);
        auto *draw=vgui::surface();
        auto *mode=GetTerrorClientMode();
        const int w=ScreenWidth(), h=ScreenHeight();
        const int x=combat_hud::CenterX(w,mode?mode->GetViewYawOffset():0.f,p->GetFOV());
        const int size=markerSize.GetInt();
        const int alpha=opacity.GetInt();
        const bool motion=markerMotion.GetBool();
        if(counter.Enabled()) counter.Paint(p,w,h,alpha,motion);
        popups.Paint(draw,GetScheme(),w,h,now,alpha,motion,headshots.GetBool(),damageMode.GetInt()!=0,healthArc.GetBool());
        if(impact.Visible(now) && (impact.lethal || hitMarker.GetBool())){
            const int tier=!impact.lethal?4:headshots.GetBool()?impact.tier:(impact.tier&2);
            art[tier].Draw(draw,x,h/2,h,size,now-impact.start,impact.duration,tier,alpha,motion);
        }
        if(!run.count || age<0 || age>=streakWindow.GetFloat()) return;
        if(markerIcons.GetBool() || markerStreak.GetBool())
            combat_hud::PaintRibbon(ribbonArt,draw,x,0,h,w,h,run.count,age,streakWindow.GetFloat(),level,
                                    alpha,motion,markerIcons.GetBool(),markerStreak.GetBool(),
                                    streakY.GetInt());
    }
};
DECLARE_HUDELEMENT(CHudKillMarker);
void UpdateCombatFeedback(int slot){
    if(auto *listener=CHudKillMarker::listeners[slot]) listener->ClientUpdate();
}
