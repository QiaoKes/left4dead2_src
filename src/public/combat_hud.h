// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cmath>
#include <algorithm>

namespace combat_hud {
enum Shape { Stock, Cross, Tee, Dot, Ring };
struct Reticle {
    int shape, length, gap, thickness;
    bool dot, outline;
    int border=1;
};

inline int ScaledPixels(int pixels,int height){
    if(pixels<=0) return 0;
    const int scaled=(pixels*(height>8640?8640:height)+540)/1080;
    return scaled>0?scaled:1;
}

inline Reticle ScaleReticle(Reticle r,int height){
    r.length=ScaledPixels(r.length,height);
    r.gap=ScaledPixels(r.gap,height);
    r.thickness=ScaledPixels(r.thickness,height);
    r.border=ScaledPixels(1,height);
    return r;
}

inline int CenterX(int width, float yaw, float fov) {
    return fov > 0 ? int((width/2)*(1.f+2.f*yaw/fov)) : width/2;
}

// The moving arms show changes in accuracy, not the pellet cone. One state
// per view; use elapsed time so drawing twice in a frame cannot double-step.
struct SpreadMotion {
    float previous=0, value=0;
    int source=-1;
    float Update(float now,int weapon,float degrees,int strength,int height){
        const float amount=degrees>0.f?degrees:0.f;
        const float target=(18.f*amount/(amount+2.f))*strength*.01f;
        const float dt=now-previous;
        if(weapon!=source || dt<0 || dt>.25f || !strength) value=target;
        else if(dt>0){
            const float rate=value<target?55.f:18.f;
            value+=(target-value)*(1.f-std::exp(-rate*dt));
            if(value-target<.01f && target-value<.01f) value=target;
        }
        previous=now;
        source=weapon;
        return value*(height/1080.f);
    }
};

inline bool Confirm(int local, int attacker, bool common, bool enemyPlayer, bool aborted) {
    return local>0 && attacker==local && !aborted && (common || enemyPlayer);
}

// Keep animation, audio and streak lifetimes independent. Refresh the fade
// on each kill but avoid replaying the snap while the marker is still solid.
inline constexpr float BurstSeconds=.060f;
// Keep center feedback independent of the ribbon's kill clustering.
// One cue per drained batch. Independent batches never suppress one another.
struct FeedbackCue { int level; bool lethal; };
constexpr FeedbackCue SelectCue(int hit,int kill,bool hitsEnabled,bool killsEnabled,bool commonKillsEnabled=true){
    // Tiers 0/1 are common kills. A separate nonlethal hit in this batch may still play.
    if(killsEnabled && kill>=0 && (commonKillsEnabled || kill>=2)) return {kill,true};
    return {hitsEnabled?hit:-1,false};
}
// Leave isolated shots and kills untouched. Reserve headroom for overlapping hit tails.
struct HitGain {
    float last=-1.f;
    float Next(float now){
        const float gap=now-last;
        last=now;
        return gap<0.f ? 1.f : (std::clamp)(gap/.075f,.4f,1.f);
    }
};
struct ImpactFeedback {
    float start=-1.f, duration=0.f;
    int tier=0;
    bool lethal=false;
    bool Visible(float now) const {
        return now>=start && now-start<duration;
    }
    void Show(float now,int level,bool kill,float killDuration){
        if(Visible(now) && now-start<.050f && (std::min)(level,2)<(std::min)(tier,2)) return;
        tier=level;
        lethal=kill;
        start=now;
        duration=kill?killDuration:(level==1?29.f/120.f:.225f);
    }
};
// Clamp only at the visible edges. User placement takes priority over other HUD elements.
constexpr int RibbonMin=0, RibbonMax=100;
constexpr int RibbonCenter(int height,int percent,int half,int rise=0){
    if(height<=2*half) return height/2;
    const int pos=(height*(std::clamp)(percent,RibbonMin,RibbonMax)+50)/100;
    return (std::clamp)(pos+rise,half,height-half);
}
constexpr int RibbonGlyphHeight(int height){
    return (std::clamp)(int(21.f*.9f*height/1080.f+.5f),8,128);
}
constexpr int RibbonAlpha(int alpha,float age,float lifetime){
    if(age<0 || age>=lifetime) return 0;
    const float t=(std::clamp)((age-.10f)/.20f,0.f,1.f);
    const float gain=1.f-.25f*t*t*(3.f-2.f*t);
    return int(alpha*gain*(std::min)(1.f,(lifetime-age)/.18f)+.5f);
}
struct KillSequence {
    int count=0, tier=0;
    float start=0, burst=0, last=0;
    bool Record(float now,int level,float window,float duration){
        if(!count || now<last || now-last>=window) count=0;
        bool newBurst=!count || now-burst>=BurstSeconds;
        if(!count || now-last>=duration*.6f) start=now;
        if(newBurst){
            burst=now;
            tier=level;
        }else if(level>tier) tier=level;
        last=now;
        ++count;
        return newBurst;
    }
};

// Fraction of a pixel inside a circular boundary. The linear ramp is the
// signed-distance approximation to a one-pixel-wide reconstruction filter.
inline float DiscCoverage(float radius,float distance){
    if(radius<=0.f) return 0.f;
    float c=radius+.5f-distance;
    return c<0.f?0.f:c>1.f?1.f:c;
}

struct RingSample { unsigned char light,alpha; };
inline RingSample SampleRing(float distance,float inner,float width,float border){
    const float outer=inner+width;
    float ink=DiscCoverage(outer,distance)-DiscCoverage(inner,distance);
    float total=DiscCoverage(outer+border,distance)-DiscCoverage(inner-border,distance);
    if(total<=0.f) return {0,0};
    // Store straight alpha. Black edging and foreground share the same
    // footprint so an opacity change never darkens the edge twice.
    return {static_cast<unsigned char>(255.f*ink/total+.5f),
            static_cast<unsigned char>(255.f*total+.5f)};
}

// Emit solid spans, so the menu and in-game reticle use identical pixel rounding.
template<class Rect>
void DrawReticle(Reticle r, int x, int y, int spread, Rect rect) {
    if(r.shape==Stock) return;
    int gap=r.gap+spread, t=r.thickness;
    for(int layer=r.outline?1:0;layer>=0;--layer){
        int edge=layer*r.border;
        auto box=[&](int a,int b,int w,int h){
            rect(x+a-edge,y+b-edge,x+a+w+edge,y+b+h+edge,edge!=0);
        };
        if(r.shape==Cross || r.shape==Tee){
            box(-gap-r.length,-t/2,r.length,t);
            box(gap,-t/2,r.length,t);
            box(-t/2,gap,t,r.length);
            if(r.shape==Cross) box(-t/2,-gap-r.length,t,r.length);
        }
        if(r.dot || r.shape==Dot) box(-t/2,-t/2,t,t);
    }
}

inline int LegacyMarkerSize(int size,int scale){
    return (size*scale+50)/100;
}

// Time is measured in seconds. Only viewport height affects marker size, so
// widening the field of view never stretches the diagonals.
struct FeedbackFrame {
    float gap;
    int length, weight, border, split, opacity;
    bool head, special;
    int tip, barWidth, barHeight, barOffset;
};

inline FeedbackFrame FeedbackAt(int viewportHeight,int size,float age,float duration,
                                int tier,int alpha,bool motion){
    if(viewportHeight<=0 || alpha<=0 || !(age>=0 && age<duration)) return {};
    const float scale=(viewportHeight>8640?8640:viewportHeight)/1080.f;
    auto px=[&](float v,int minimum=1){
        int rounded=int(v*scale+.5f);
        return rounded<minimum?minimum:rounded;
    };
    // Design coordinates at 1440p, size 14. Each diagonal's length and
    // gap are projected onto the screen axes, not measured along the arm.
    const bool hit=tier==4, head=(tier&1)!=0, special=(tier&2)!=0;
    const bool split=head || special;
    const float unit=(std::clamp)(size,4,48)*scale*(.75f/14.f);
    auto length=[&](float n){return (std::max)(1,int(n*unit+.5f));};
    const float settle=(std::min)(duration*.45f,.045f);
    float kick=motion && age<settle?1.f-age/settle:0.f;
    kick=kick*kick*kick;
    const float tail=(std::min)(duration*.5f,.100f);
    const float t=(std::min)(1.f,(duration-age)/tail);
    const int opacity=int((std::min)(alpha,255)*t*t*(3.f-2.f*t)+.5f);
    const float gap=unit*((hit?12.f:16.f)*.70710678f+kick*(special?9.f:6.f));
    const float bounce=motion && age>.045f && age<.15f?(age-.045f)/.105f:0.f;
    const int offset=length(29.f+5.f*kick-6.f*bounce*(1.f-bounce));
    return {(std::max)(3.f,gap),length((hit?16.f:split?20.f:25.f)*.70710678f),
            length(hit?2.2f:split?5.f:4.f),px(.65f),length(1.77f),opacity,head,special,
            split?length(5.66f):0,length(12.f),length(4.f),offset};
}

// A diagonal arm in local pixel coordinates. Both the end caps and sides
// are measured perpendicular to their edges, including the headshot split.
struct ArmSample {
    float ink,alpha;
    bool accent;
};
inline ArmSample SampleArm(const FeedbackFrame &f,float x,float y){
    const float along=(x+y)*.5f;
    const bool accent=f.tip && along>=f.length+f.split*.5f;
    const float start=accent?float(f.length+f.split):0.f;
    const float end=accent?start+f.tip:float(f.length);
    const float cap=1.41421356f*std::fmax(start-along,along-end);
    const float side=.70710678f*std::fabs(x-y)-.5f*f.weight;
    const float d=std::fmax(cap,side);
    const float ink=(std::clamp)(.5f-d,0.f,1.f);
    const float outer=(std::clamp)(.5f+.75f*f.border-d,0.f,1.f);
    return {ink,ink+.60f*(outer-ink),accent};
}
}
