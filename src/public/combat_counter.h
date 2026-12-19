// SPDX-License-Identifier: GPL-3.0-only
// Skull paths and category colors from GVHBOX, L4D2-Damage-Kill-HUD-Hitmarkers
// 61d43bb, src/dmg_hud/assets/skull.svg and build_dmg_hud_vpk.py.
// MIT (c) 2026 GVHBOX, see game/client/terror/hud/feedback/gvhbox/GVHBOX-MIT.txt.
#pragma once
#include "vgui/isurface.h"
#include "tier1/utlvector.h"
#include "combat_totals.h"

namespace combat_hud {
// The atlas is built once per size. A single texture holds the skull and
// tabular digits so the three counts need no font lookup or string layout.
class CounterArt {
    int texture=-1, height=0, atlasW=0, atlasH=0;
    struct Point { float x,y; };
    struct Outline {
        Point points[256];
        int count=0;
        void Line(float x,float y){
            if(count<ARRAYSIZE(points)) points[count++]={x,y};
        }
        void Curve(float ax,float ay,float bx,float by,float x,float y){
            if(count<=0 || count+12>ARRAYSIZE(points)) return;
            Point p=points[count-1];
            for(int i=1;i<=12;++i){
                float t=i/12.f,u=1-t;
                Line(p.x*u*u*u+3*t*u*(ax*u+bx*t)+x*t*t*t,
                     p.y*u*u*u+3*t*u*(ay*u+by*t)+y*t*t*t);
            }
        }
        // Integrate horizontal coverage analytically at sixteen subpixel heights.
        void Fill(unsigned char *base,int stride,int size,bool inset=false){
            if(count<3 || size<=0 || size>128 || stride<size) return;
            for(int y=0;y<size;++y){
                float coverage[128]{};
                for(int sub=0;sub<16;++sub){
                    float scan=(y+(sub+.5f)/16.f)*155.f/size+52;
                    float edges[16];
                    int n=0;
                    Point a=points[count-1];
                    for(int i=0;i<count;++i){
                        Point b=points[i];
                        if((a.y>scan)!=(b.y>scan)){
                            if(n>=ARRAYSIZE(edges)) return;
                            float x=(a.x+(b.x-a.x)*(scan-a.y)/(b.y-a.y)-50.5f)*size/155.f;
                            int j=n++;
                            while(j && edges[j-1]>x){ edges[j]=edges[j-1]; --j; }
                            edges[j]=x;
                        }
                        a=b;
                    }
                    for(int i=1;i<n;i+=2){
                        float l=edges[i-1],r=edges[i];
                        for(int x=MAX(0,int(l));x<size && x<r;++x)
                            coverage[x]+=(MIN(r,x+1.f)-MAX(l,float(x)))/16.f;
                    }
                }
                for(int x=0;x<size;++x){
                    unsigned char *pixel=base+4*(y*stride+x);
                    if(inset && coverage[x]<=0.f) continue;
                    float light=inset?255.f-240.f*coverage[x]:255.f;
                    pixel[0]=pixel[1]=pixel[2]=static_cast<unsigned char>(light+.5f);
                    if(!inset) pixel[3]=static_cast<unsigned char>(255*coverage[x]+.5f);
                }
            }
            count=0;
        }
    };
    void Skull(unsigned char *base){
        Outline p;
        p.Line(128,52);
        p.Curve(82,52,56,82,56,121);
        p.Curve(56,143,65,159,78,168);
        p.Line(78,188);
        p.Curve(78,199,86,207,97,207);
        p.Line(159,207);
        p.Curve(170,207,178,199,178,188);
        p.Line(178,168);
        p.Curve(191,159,200,143,200,121);
        p.Curve(200,82,174,52,128,52);
        p.Fill(base,atlasW,height);
        for(int sign=-1;sign<=1;sign+=2){
            auto mirror=[&](int x){return float(128+sign*(x-128));};
            p.Line(mirror(78),127);
            p.Curve(mirror(76),110,mirror(90),100,mirror(107),106);
            p.Curve(mirror(117),109,mirror(120),124,mirror(113),135);
            p.Curve(mirror(105),145,mirror(81),142,mirror(78),127);
            p.Fill(base,atlasW,height,true);
        }
        p.Line(128,139);
        p.Curve(121,150,116,161,120,166);
        p.Curve(122,169,126,167,128,164);
        p.Curve(130,167,134,169,136,166);
        p.Curve(140,161,135,150,128,139);
        p.Fill(base,atlasW,height,true);
        for(int x=99;x<=147;x+=24){
            p.Line(x,209); p.Line(x,186);
            p.Curve(x,181,x+10,181,x+10,186);
            p.Line(x+10,209);
            p.Line(x,209);
        }
        p.Fill(base,atlasW,height,true);
    }
    // Compact tabular figures. Holes use the same even-odd scan conversion.
    void Digit(unsigned char *base,int digit){
        Outline p;
        auto oval=[&](float left,float top,float right,float bottom){
            float cx=(left+right)/2,cy=(top+bottom)/2;
            float dx=.56f*(right-left)/2,dy=.56f*(bottom-top)/2;
            p.Line(cx,top);
            p.Curve(cx-dx,top,left,cy-dy,left,cy);
            p.Curve(left,cy+dy,cx-dx,bottom,cx,bottom);
            p.Curve(cx+dx,bottom,right,cy+dy,right,cy);
            p.Curve(right,cy-dy,cx+dx,top,cx,top);
        };
        switch(digit){
        case 10: // Multiplication sign, vertically centered on the figures.
            p.Line(58,100); p.Line(74,84); p.Line(106,116); p.Line(138,84);
            p.Line(154,100); p.Line(122,132); p.Line(154,164); p.Line(138,180);
            p.Line(106,148); p.Line(74,180); p.Line(58,164); p.Line(90,132); break;
        case 0:
            oval(55,52,151,207); oval(80,76,126,183); break;
        case 1:
            p.Line(66,78); p.Line(101,54); p.Line(123,54);
            p.Line(123,205); p.Line(96,205); p.Line(96,85); p.Line(66,105); break;
        case 2:
            p.Line(55,96); p.Curve(56,36,151,37,151,95);
            p.Curve(151,123,123,141,87,181); p.Line(151,181); p.Line(151,205);
            p.Line(55,205); p.Line(55,182); p.Curve(101,129,125,113,125,96);
            p.Curve(125,68,81,68,81,96); break;
        case 3:
            p.Line(56,93); p.Curve(58,32,177,42,144,110);
            p.Line(129,126); p.Curve(179,151,140,236,72,197);
            p.Curve(60,189,55,178,54,164); p.Line(80,164);
            p.Curve(85,193,126,188,126,161);
            p.Curve(126,137,106,139,91,139); p.Line(91,115);
            p.Curve(105,115,124,115,124,94); p.Curve(124,69,84,68,82,93); break;
        case 4:
            p.Line(100,54); p.Line(128,54); p.Line(80,148); p.Line(112,148);
            p.Line(112,112); p.Line(137,112); p.Line(137,148); p.Line(154,148);
            p.Line(154,171); p.Line(137,171); p.Line(137,205); p.Line(112,205);
            p.Line(112,171); p.Line(53,171); p.Line(53,148); break;
        case 5:
            p.Line(60,54); p.Line(145,54); p.Line(145,78); p.Line(84,78);
            p.Line(82,112); p.Curve(123,92,152,117,152,154);
            p.Curve(152,221,60,225,54,166); p.Line(80,166);
            p.Curve(87,193,127,188,127,155); p.Curve(127,125,94,122,81,141);
            p.Line(56,141); break;
        case 6: case 9:
            p.Line(151,92); p.Line(125,92); p.Curve(120,65,80,69,80,111);
            p.Line(80,119); p.Curve(108,93,152,114,152,155);
            p.Curve(152,223,54,225,54,153); p.Line(54,110);
            p.Curve(54,36,143,35,151,92);
            oval(79,131,127,184);
            p.Line(151,92);
            if(digit==9) for(int i=0;i<p.count;++i){
                p.points[i].x=206-p.points[i].x;
                p.points[i].y=259-p.points[i].y;
            }
            break;
        case 7:
            p.Line(55,54); p.Line(151,54); p.Line(151,76);
            p.Line(98,205); p.Line(69,205); p.Line(123,78); p.Line(55,78); break;
        case 8:
            p.Line(103,52); p.Curve(146,52,163,101,132,125);
            p.Curve(168,146,154,207,103,207); p.Curve(52,207,38,146,74,125);
            p.Curve(43,101,60,52,103,52);
            oval(83,74,123,114); oval(79,136,127,185); break;
        }
        p.Fill(base,atlasW,height);
    }
    // Bake a faint one-pixel keyline directly into straight-alpha texels.
    // Keep the original alpha row separate so the edge cannot grow in-place.
    void Keyline(unsigned char *base,int wide){
        unsigned char mask[130][130]{};
        for(int y=0;y<height;++y)
            for(int x=0;x<wide;++x)
                mask[y+1][x+1]=base[4*(y*atlasW+x)+3];
        for(int y=0;y<height+2;++y) for(int x=0;x<wide+2;++x){
            const int a=mask[y][x];
            int nearAlpha=0;
            if(x>0) nearAlpha=MAX(nearAlpha,mask[y][x-1]);
            if(y>0) nearAlpha=MAX(nearAlpha,mask[y-1][x]);
            if(x<=wide) nearAlpha=MAX(nearAlpha,mask[y][x+1]);
            if(y<=height) nearAlpha=MAX(nearAlpha,mask[y+1][x]);
            if(nearAlpha<=a) continue;
            auto *p=base+4*((y-1)*atlasW+x-1);
            int total=a+((nearAlpha-a)*85+127)/255;
            if(!total) continue;
            p[0]=p[1]=p[2]=static_cast<unsigned char>((p[0]*a+total/2)/total);
            p[3]=static_cast<unsigned char>(total);
        }
    }
    void Build(vgui::ISurface *s,int h){
        if(texture>=0) s->DestroyTextureID(texture);
        texture=s->CreateNewTextureID(true);
        if(texture<0) return;
        height=h;
        atlasW=4; atlasH=4;
        while(atlasW<4*(height+2)) atlasW*=2;
        while(atlasH<3*(height+2)) atlasH*=2;
        CUtlVector<unsigned char> bytes;
        bytes.SetCount(atlasW*atlasH*4);
        V_memset(bytes.Base(),0,bytes.Count());
        for(int i=0;i<12;++i){
            auto *cell=bytes.Base()+4*((height+2)*(i%4+(i/4)*atlasW)+atlasW+1);
            if(i==0) Skull(cell);
            else Digit(cell,i-1);
            Keyline(cell,i==0?height:Step(height));
        }
        s->DrawSetTextureRGBA(texture,bytes.Base(),atlasW,atlasH);
    }
public:
    CounterArt()=default;
    CounterArt(const CounterArt&)=delete;
    CounterArt& operator=(const CounterArt&)=delete;
    ~CounterArt(){ if(texture>=0) vgui::surface()->DestroyTextureID(texture); }
    static int Step(int h){ return (h*74+50)/100; }
    bool Bind(vgui::ISurface *s,int h){
        if(h<8 || h>128) return false;
        if(texture<0 || h!=height) Build(s,h);
        if(texture<0) return false;
        s->DrawSetTexture(texture);
        return true;
    }
    void Glyph(vgui::ISurface *s,int x,int top,int index) const {
        const int pitch=height+2;
        const int u=(index%4)*pitch,v=(index/4)*pitch;
        const int wide=index?Step(height)+2:pitch;
        s->DrawTexturedSubRect(x-1,top-1,x-1+wide,top-1+pitch,float(u)/atlasW,float(v)/atlasH,
                               float(u+wide)/atlasW,float(v+pitch)/atlasH);
    }
    void Number(vgui::ISurface *s,int x,int top,int n,int digits) const {
        for(int j=digits-1;j>=0;--j,n/=10) Glyph(s,x+j*Step(height),top,1+n%10);
    }
    void Paint(vgui::ISurface *s,int x,int y,int viewportHeight,int scale,int alpha,
               KillTotals totals,const float *pulse=nullptr){
        if(alpha<=0 || viewportHeight<120 || scale<=0) return;
        int h=clamp(int(22.f*viewportHeight*scale/108000.f+.5f),8,128);
        if(!Bind(s,h)) return;
        const int values[]={totals.common,totals.special,totals.boss};
        const Color colors[]={Color(104,255,156,alpha),Color(255,224,92,alpha),Color(233,155,155,alpha)};
        const int step=Step(h),pad=(h+5)/6,gap=(h*3+1)/2;
        int digits[3]={1,1,1},width=2*gap;
        for(int i=0;i<3;++i){
            for(int n=values[i];n>=10;n/=10) ++digits[i];
            width+=h+pad+digits[i]*step;
        }
        int left=x-width/2;
        for(int i=0;i<3;++i){
            int top=y-h/2-(pulse?int(h*.3f*pulse[i]+.5f):0);
            s->DrawSetColor(colors[i]);
            Glyph(s,left,top,0);
            Number(s,left+h+pad,top,MAX(0,values[i]),digits[i]);
            left+=h+pad+digits[i]*step+gap;
        }
        s->DrawSetTexture(-1);
    }
};
}
