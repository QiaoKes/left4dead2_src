// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "combat_hud.h"
#include "vgui/isurface.h"
#include "tier1/utlvector.h"

namespace combat_hud {
// Batch solid scanlines by color.
template<int Capacity>
class SpanBatch {
    vgui::IntRect rects[Capacity];
    int count=0;
    vgui::ISurface *surface;
public:
    explicit SpanBatch(vgui::ISurface *s):surface(s){}
    void Flush(){
        if(count) surface->DrawFilledRectArray(rects,count);
        count=0;
    }
    void Add(int x0,int y0,int x1,int y1){
        if(count==Capacity) Flush();
        rects[count++]={x0,y0,x1,y1};
    }
};
class RingMask {
    int id=-1,side=0,inner16=-1,width=0,border=0;
    CUtlVector<unsigned char> pixels;
public:
    void Release(){
        if(id!=-1) vgui::surface()->DestroyTextureID(id);
        id=-1;
        side=0;
        inner16=-1;
        pixels.Purge();
    }
    void Draw(vgui::ISurface *draw,int x,int y,float radius,int thickness,int edge,Color ink,float fraction=1.f){
        if(!ink.a() || !(radius>=0 && radius<=1024) || !(fraction>0)) return;
        int key=int(radius*16+.5f);
        float inner=key/16.f;
        int extent=(key+15)/16+thickness+edge+1;
        if(extent>side){
            Release();
            side=32;
            while(side<extent) side*=2;
            pixels.SetCount(side*side*4);
            V_memset(pixels.Base(),0,pixels.Count());
        }
        if(id<0 || key!=inner16 || width!=thickness || border!=edge){
            const float lo=MAX(0.f,inner-edge-.5f),hi=inner+thickness+edge+.5f;
            for(int j=0;j<extent;++j){
                float dy=j+.5f;
                for(int i=0;i<=j;++i){
                    float dx=i+.5f;
                    float dist2=dx*dx+dy*dy;
                    RingSample sample{};
                    if(dist2>lo*lo && dist2<hi*hi)
                        sample=SampleRing(sqrtf(dist2),inner,thickness,edge);
                    auto put=[&](int index){
                        auto *p=pixels.Base()+index*4;
                        p[0]=p[1]=p[2]=sample.light;
                        p[3]=sample.alpha;
                    };
                    put(j*side+i);
                    if(i!=j) put(i*side+j);
                }
            }
            if(id<0){
                id=draw->CreateNewTextureID(true);
                if(id<0) return;
                draw->DrawSetTextureRGBA(id,pixels.Base(),side,side);
            }else{
                // DrawUpdateRegionTextureRGBA reads rows at the full texture pitch.
                draw->DrawUpdateRegionTextureRGBA(id,0,0,pixels.Base(),extent,extent,IMAGE_FORMAT_RGBA8888);
            }
            inner16=key;
            width=thickness;
            border=edge;
        }
        draw->DrawSetTexture(id);
        draw->DrawSetColor(ink);
        const float uv=float(extent)/side;
        for(int sy=-1;sy<=1;sy+=2) for(int sx=-1;sx<=1;sx+=2){
            if(fraction<1.f){
                // A clockwise health arc. Crop only the final quadrant, so
                // changing health never invalidates the shared AA texture.
                const int sector=sy<0?(sx>0?0:3):(sx>0?1:2);
                const float part=fraction*4.f-sector;
                if(part<=0.f) continue;
                if(part<1.f){
                    const float a=part*1.57079633f;
                    const float along=cosf(a), across=sinf(a);
                    const float extentScale=1.f/MAX(along,across);
                    vgui::Vertex_t points[4];
                    int n=0;
                    auto add=[&](float start,float end){
                        float u=(sector&1)?start:end, v=(sector&1)?end:start;
                        points[n++].Init(Vector2D(x+sx*u*extent,y+sy*v*extent),Vector2D(u*uv,v*uv));
                    };
                    add(0,0);
                    add(1,0);
                    if(part>.5f) add(1,1);
                    add(along*extentScale,across*extentScale);
                    draw->DrawTexturedPolygon(n,points);
                    continue;
                }
            }
            // Keep winding fixed and mirror UVs, not pixel coordinates.
            float l=sx<0?x-extent:x, t=sy<0?y-extent:y;
            float u=sx<0?uv:0, v=sy<0?uv:0;
            vgui::Vertex_t quad[4];
            quad[0].Init(Vector2D(l,t),Vector2D(u,v));
            quad[1].Init(Vector2D(l+extent,t),Vector2D(uv-u,v));
            quad[2].Init(Vector2D(l+extent,t+extent),Vector2D(uv-u,uv-v));
            quad[3].Init(Vector2D(l,t+extent),Vector2D(u,uv-v));
            draw->DrawTexturedPolygon(4,quad);
        }
        draw->DrawSetTexture(-1);
    }
};

inline void PaintReticle(vgui::ISurface *draw, Reticle r,int x,int y,float spread,Color ink,RingMask *ring){
    if(!ink.a()) return;
    if(r.shape==Ring){
        if(ring) ring->Draw(draw,x,y,r.gap+spread,r.thickness,r.outline?r.border:0,ink);
        if(!r.dot) return;
    }
    SpanBatch<5> spans(draw);
    bool outline=r.outline;
    draw->DrawSetColor(outline?Color(0,0,0,ink.a()):ink);
    DrawReticle(r,x,y,int(spread),[&](int a,int b,int c,int d,bool edge){
        if(outline!=edge){
            spans.Flush();
            draw->DrawSetColor(ink);
            outline=edge;
        }
        spans.Add(a,b,c,d);
    });
    spans.Flush();
}
// Cache four subpixel positions of one arm. Mirroring the tile keeps the
// center clear, and animation / fade never uploads textures.
class FeedbackArt {
    int id=-1, tile=0, side=0, pad=0;
    FeedbackFrame key{};
    void Build(vgui::ISurface *s,const FeedbackFrame &f){
        if(id>=0) s->DestroyTextureID(id);
        id=s->CreateNewTextureID(true);
        if(id<0) return;
        key=f;
        pad=(f.weight+1)/2+f.border+2;
        tile=f.length+(f.tip?f.split+f.tip:0)+2*pad+1;
        side=32;
        while(side<2*tile) side*=2;
        CUtlVector<unsigned char> data;
        data.SetCount(side*side*4);
        V_memset(data.Base(),0,data.Count());
        for(int phase=0;phase<4;++phase){
            int offset=(phase%2)*tile+(phase/2)*tile*side;
            const float origin=pad+phase*.25f-.5f;
            const int band=f.weight+3*f.border+2;
            for(int j=0;j<tile;++j) for(int i=MAX(0,j-band);i<=j;++i){
                auto pixel=SampleArm(f,i-origin,j-origin);
                if(!pixel.alpha) continue;
                const Color gold(255,198,70,255),white(246,248,250,255);
                Color rgb=pixel.accent?(f.special?(f.head?gold:Color(255,229,154,255)):white):
                    f.head?Color(255,80,61,255):f.special?gold:white;
                auto put=[&](int index){
                    auto *p=data.Base()+4*(offset+index);
                    for(int c=0;c<3;++c) p[c]=static_cast<unsigned char>(rgb[c]*pixel.ink/pixel.alpha+.5f);
                    p[3]=static_cast<unsigned char>(pixel.alpha*255+.5f);
                };
                put(j*side+i);
                if(i!=j) put(i*side+j);
            }
        }
        s->DrawSetTextureRGBA(id,data.Base(),side,side);
    }
public:
    FeedbackArt()=default;
    FeedbackArt(const FeedbackArt&)=delete;
    FeedbackArt& operator=(const FeedbackArt&)=delete;
    ~FeedbackArt(){ if(id>=0) vgui::surface()->DestroyTextureID(id); }
    void Draw(vgui::ISurface *s,int x,int y,int viewportHeight,int size,
              float age,float duration,int tier,int alpha,bool motion){
        auto f=FeedbackAt(viewportHeight,size,age,duration,tier,alpha,motion);
        if(!f.opacity) return;
        if(id<0 || key.length!=f.length || key.weight!=f.weight || key.border!=f.border ||
           key.split!=f.split || key.tip!=f.tip || key.head!=f.head || key.special!=f.special) Build(s,f);
        if(id<0) return;
        const int q=int(f.gap*4+.5f),phase=q%4;
        int start=q/4-pad;
        int skip=MAX(0,1-start);
        float u=(phase%2)*tile,v=(phase/2)*tile;
        s->DrawSetTexture(id);
        s->DrawSetColor(255,255,255,f.opacity);
        for(int sy=-1;sy<=1;sy+=2) for(int sx=-1;sx<=1;sx+=2){
            const int a=start+skip,b=start+tile;
            s->DrawTexturedSubRect(x+(sx<0?-b:a),y+(sy<0?-b:a),x+(sx<0?-a:b),y+(sy<0?-a:b),
                (u+(sx<0?tile:skip))/side,(v+(sy<0?tile:skip))/side,
                (u+(sx<0?skip:tile))/side,(v+(sy<0?skip:tile))/side);
        }
        s->DrawSetTexture(-1);
        if(f.special){
            const int left=x-f.barWidth/2, edge=f.border;
            for(int sign=-1;sign<=1;sign+=2){
                const int top=y+sign*f.barOffset-f.barHeight/2;
                s->DrawSetColor(5,9,12,f.opacity*3/5);
                s->DrawFilledRect(left-edge,top-edge,left+f.barWidth+edge,top+f.barHeight+edge);
                s->DrawSetColor(255,198,70,f.opacity);
                s->DrawFilledRect(left,top,left+f.barWidth,top+f.barHeight);
            }
        }
    }
};
}
