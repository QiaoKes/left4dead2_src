// SPDX-License-Identifier: GPL-3.0-only
// Skull geometry adapted from GVHBOX, see game/client/terror/hud/feedback/gvhbox/GVHBOX-MIT.txt.
#pragma once
#include "combat_counter.h"
#include "combat_hud.h"

namespace combat_hud {
inline void PaintRibbon(CounterArt &art,vgui::ISurface *draw,int x,int topY,int areaHeight,int viewportWidth,int viewportHeight,
                        int count,float age,float window,int tier,int alpha,bool motion,
                        bool icons,bool streak,int percent){
    const bool combo=streak && count>1;
    if((!icons && !combo) || count<=0 || age<0 || alpha<=0 || window<=0) return;
    const float lifetime=combo?window:.55f;
    if(age>=lifetime || viewportHeight<160 || viewportWidth<200) return;
    const float scale=(viewportHeight>8640?8640:viewportHeight)/1080.f;
    auto px=[&](float value){
        int n=int(value*scale+.5f);
        return n>0?n:1;
    };
    const int a=RibbonAlpha(alpha,age,lifetime);
    if(!a) return;
    // Animate position only. A change in streak or animation never rebuilds the atlas.
    float rise=motion && age<.14f ? 1.f-age/.14f : 0.f;
    rise*=rise;
    const int half=px(15.3f);
    const int cy=topY+RibbonCenter(areaHeight,percent,half,int(rise*5.f*scale+.5f));
    const int glyphH=RibbonGlyphHeight(viewportHeight),step=CounterArt::Step(glyphH);
    if(count>9999) count=9999;
    int digits=count>=1000?4:count>=100?3:count>=10?2:1;
    int iconWidth=icons?glyphH:0;
    int numberWidth=combo?(digits+1)*step:0;
    int gap=icons && combo?px(4.5f):0;
    int width=iconWidth+gap+numberWidth;
    int left=x-width/2, right=left+width;
    int pad=px(8);
    if(left<pad || right+pad>=viewportWidth || areaHeight<2*half) return;
    const bool head=(tier&1)!=0, special=(tier&2)!=0;
    Color accent=special?Color(255,198,70,a):head?Color(255,98,79,a):Color(194,240,215,a);
    if(!art.Bind(draw,glyphH)) return;
    const int top=cy-glyphH/2;
    if(icons){
        draw->DrawSetColor(accent);
        art.Glyph(draw,left,top,0);
    }
    if(combo){
        draw->DrawSetColor(255,255,255,a);
        art.Glyph(draw,left+iconWidth+gap,top,11);
        art.Number(draw,left+iconWidth+gap+step,top,count,digits);
    }
    draw->DrawSetTexture(-1);
    if(combo){
        // Keep the streak window readable without turning it into a high-pressure timer.
        int line=px(1), bar=cy+half-line;
        draw->DrawSetColor(255,255,255,a/10);
        draw->DrawFilledRect(left,bar,right,bar+line);
        draw->DrawSetColor(accent.r(),accent.g(),accent.b(),a*3/5);
        int remaining=int(width*(1.f-age/window)+.5f);
        if(remaining>0) draw->DrawFilledRect(left,bar,left+remaining,bar+line);
    }
}
}
