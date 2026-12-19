// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "combat_damage.h"
#include "combat_hud_surface.h"
#include "cdll_util.h"
#include "vgui/ischeme.h"

namespace combat_hud {
// Only snapshots are retained. A popup never follows an entity through cover,
// and a reused entity index can't inherit an old target's running total.
class DamagePopups {
    struct Popup {
        unsigned handle;
        int tick, amount, health, maximum;
        float x,y,z, time;
        bool head, special, cumulative;
        int lane;
    };
    static constexpr int Capacity=16;
    static constexpr float Lifetime=.70f;
    Popup items[Capacity]{};
    int count=0, lane=0;
    RingMask ring;
public:
    ~DamagePopups(){ring.Release();}
    void Reset(){ count=lane=0; }
    bool Active(float now){
        for(int i=count-1;i>=0;--i){
            const float age=now-items[i].time;
            if(age<0 || age>=Lifetime) items[i]=items[--count];
        }
        return count!=0;
    }
    void Record(const DamageSample &sample,float now,int mode,bool healthRing){
        const bool special=sample.special || sample.boss;
        const bool showRing=healthRing && special && sample.maxHealth>0;
        if(!mode && !showRing) return;
        const bool sum=mode==2;
        int replace=-1, oldest=0;
        int damage=mode?sample.amount:0;
        bool head=sample.head;
        for(int i=0;i<count;++i){
            auto &old=items[i];
            if(old.time<items[oldest].time) oldest=i;
            if(old.handle!=sample.handle) continue;
            // One health arc per target. Merge same-tick pellet damage even
            // in individual mode. Never merge across handles or expirations.
            old.maximum=0;
            if(now-old.time>=Lifetime || now<old.time) continue;
            if(!mode || old.tick==sample.tick || (sum && old.cumulative)){
                replace=i;
                if(mode){
                    damage+=old.amount;
                    head|=old.head;
                }
            }
        }
        if(!damage && (!showRing || sample.health<=0)) return;
        const int side=replace>=0?items[replace].lane:((lane++&1)?1:-1);
        const int index=replace>=0?replace:(count<Capacity?count++:oldest);
        items[index]={sample.handle,sample.tick,damage,sample.health,showRing?sample.maxHealth:0,
                      sample.x,sample.y,sample.z,now,head,special,sum,side};
    }

    void Paint(vgui::ISurface *draw,vgui::HScheme scheme,int w,int h,float now,int alpha,
               bool motion,bool showHead,bool numbers,bool health){
        if(!count || !alpha || (!numbers && !health)) return;
        const auto font=vgui::scheme()->GetIScheme(scheme)->GetFont("DefaultMedium",true);
        const int px=ScaledPixels(1,h), radius=ScaledPixels(12,h), stroke=ScaledPixels(3,h);
        for(int i=0;i<count;++i){
            const auto &item=items[i];
            const float age=now-item.time;
            if(age<0 || age>=Lifetime) continue;
            const int a=int(alpha*MIN(1.f,(Lifetime-age)/.20f));
            const bool arc=health && item.maximum>0 && item.health>0;
            const bool text=numbers && item.amount>0;
            if(!a || (!text && !arc)) continue;
            int x,y;
            if(!GetVectorInScreenSpace(Vector(item.x,item.y,item.z),x,y)) continue;
            if(x<0 || x>=w || y<0 || y>=h) continue;
            const float t=motion?age/Lifetime:0.f;
            const float scale=h/1080.f;
            y-=int((43+52*t-15*t*t)*scale);
            x+=int(item.lane*(19+22*t)*scale);
            const Color color=showHead && item.head?Color(255,99,82,a):
                              item.special?Color(255,214,94,a):Color(245,248,255,a);
            if(arc){
                ring.Draw(draw,x,y,float(radius),stroke,px,Color(28,30,34,a));
                const float fraction=MIN(1.f,float(item.health)/item.maximum);
                ring.Draw(draw,x,y,float(radius),stroke,px,
                          fraction<.25f?Color(255,91,77,a):Color(255,195,72,a),fraction);
                y-=radius+stroke+ScaledPixels(13,h);
            }
            if(!text || !font) continue;
            wchar_t digits[16];
            V_snwprintf(digits,ARRAYSIZE(digits),L"%d",item.amount);
            int tw,th;
            draw->GetTextSize(font,digits,tw,th);
            draw->DrawSetTextFont(font);
            const int len=Q_wcslen(digits);
            draw->DrawSetTextColor(10,12,14,a);
            draw->DrawSetTextPos(x-tw/2+px,y-th/2+px);
            draw->DrawPrintText(digits,len);
            draw->DrawSetTextColor(color);
            draw->DrawSetTextPos(x-tw/2,y-th/2);
            draw->DrawPrintText(digits,len);
        }
    }
};
}
