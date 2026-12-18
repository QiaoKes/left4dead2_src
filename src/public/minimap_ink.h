// SPDX-License-Identifier: GPL-3.0-only
// L4D2 Reborn contributors. GPLv3 section 7(b) applies only to authorized
// Reborn contributions. See README.md#attribution-under-gplv3-section-7b.
#pragma once
#include "vgui/isurface.h"

// HUD and settings thumbnail share the same vector symbols.
namespace radar_ink {
// A single radial quadrant is mirrored about the exact pixel center. This
// covers the polygon edge with a fully opaque band, then fades over one pixel.
class Rim {
    int id=-1, previous=0, side=0;
    bool square=false;
public:
    void Release(){
        if(id!=-1) vgui::surface()->DestroyTextureID(id);
        id=-1;
        previous=0;
        side=0;
    }
    void Prepare(int radius,bool round){
        auto* s=vgui::surface();
        if(radius<3 || radius>512) return;
        if(radius>side){
            Release();
            side=64;
            while(side<radius) side*=2;
        }
        if(id==-1 || previous!=radius || square==round){
            if(id==-1) id=s->CreateNewTextureID(true);
            previous=radius;
            square=!round;
            auto* data=new unsigned char[side*side*4]();
            float width=radius<60?1.35f:2.2f;
            float extent=radius-width-.65f;
            float corner=round?extent:extent*.16f;
            for(int y=0;y<radius;++y){
                for(int x=0;x<radius;++x){
                    float u=MAX(0.f,x+.5f-extent+corner),v=MAX(0.f,y+.5f-extent+corner);
                    float d=sqrtf(u*u+v*v)-corner;
                    float a=clamp(width+.5f-fabsf(d),0.f,1.f);
                    float light=clamp((radius<60?1.1f:1.35f)-fabsf(d-.15f),0.f,1.f);
                    auto* pixel=data+(y*side+x)*4;
                    pixel[0]=12+159*light;
                    pixel[1]=18+185*light;
                    pixel[2]=21+187*light;
                    pixel[3]=255*a;
                }
            }
            s->DrawSetTextureRGBA(id,data,side,side);
            delete[] data;
        }
    }
    void Draw(Vector2D center,int radius,bool round){
        Prepare(radius,round);
        if(id==-1 || radius!=previous) return;
        auto* s=vgui::surface();
        s->DrawSetTexture(id);
        s->DrawSetColor(255,255,255,255);
        float uv=float(radius)/side;
        for(int i=0;i<4;++i){
            float dx=i==0||i==3?radius:-radius,dy=i<2?radius:-radius;
            vgui::Vertex_t v[4];
            v[0].Init(center,Vector2D(0,0));
            v[1].Init(center+Vector2D(dx,0),Vector2D(uv,0));
            v[2].Init(center+Vector2D(dx,dy),Vector2D(uv,uv));
            v[3].Init(center+Vector2D(0,dy),Vector2D(0,uv));
            if(dx*dy<0){auto tmp=v[1];v[1]=v[3];v[3]=tmp;}
            s->DrawTexturedPolygon(4,v);
        }
        s->DrawSetTexture(-1);
    }
};
// Normalized perimeter in clockwise screen order. Cache the trigonometry.
inline const Vector2D& Perimeter(int i,bool round){
    static const auto shapes=[]{
        struct Outline {Vector2D circle[64],square[64];} p;
        for(int j=0;j<64;++j){
            float a=j*6.2831853f/64;
            p.circle[j].Init(cosf(a),sinf(a));
            int corner=j/16;
            float b=(corner+(j%16)/15.f)*1.5707963f;
            float x=(corner==0||corner==3)?.84f:-.84f;
            float y=corner<2?.84f:-.84f;
            p.square[j].Init(x+.16f*cosf(b),y+.16f*sinf(b));
        }
        return p;
    }();
    return round?shapes.circle[i]:shapes.square[i];
}
inline void Triangle(Vector2D a,Vector2D b,Vector2D c,Color color){
    vgui::Vertex_t v[]={vgui::Vertex_t(a),vgui::Vertex_t(b),vgui::Vertex_t(c)};
    auto* s=vgui::surface();
    s->DrawSetColor(color);
    s->DrawTexturedPolygon(3,v);
}
inline void Disk(Vector2D center,float radius,Color color,int count=16,bool round=true){
    vgui::Vertex_t v[64];
    for(int i=0;i<count;++i) v[i].Init(center+Perimeter(i*64/count,round)*radius);
    auto* s=vgui::surface();
    s->DrawSetColor(color);
    s->DrawTexturedPolygon(count,v);
}
inline void Stroke(Vector2D a,Vector2D b,float halfWidth,Color color){
    Vector2D d=b-a;
    if(d.LengthSqr()<.01f) return;
    Vector2D n=Vector2D(-d.y,d.x)*(halfWidth/d.Length());
    vgui::Vertex_t v[]={vgui::Vertex_t(a-n),vgui::Vertex_t(b-n),vgui::Vertex_t(b+n),vgui::Vertex_t(a+n)};
    auto* s=vgui::surface();
    s->DrawSetColor(color);
    s->DrawTexturedPolygon(4,v);
}
inline void Player(Vector2D center,Vector2D dir,float scale){
    Vector2D side(-dir.y,dir.x);
    auto arrow=[&](float r,Color color){
        auto nose=center+dir*r,base=center-dir*(r*.7f),notch=center-dir*(r*.33f);
        Triangle(nose,base+side*(r*.71f),notch,color);
        Triangle(nose,notch,base-side*(r*.71f),color);
    };
    arrow(scale*1.25f,Color(8,15,21,255));
    arrow(scale,Color(248,252,255,255));
}
inline void Mate(Vector2D p,float radius,int index,float height){
    static const Color colors[]={Color(74,211,255,255),Color(116,244,159,255),
        Color(255,148,92,255),Color(211,153,255,255)};
    Color color=colors[index&3];
    Disk(p,radius+1.5f,Color(8,15,21,255));
    Disk(p,radius,color);
    if(fabsf(height)>80){
        float dy=height>0?-1.f:1.f;
        auto base=p+Vector2D(0,dy*(radius+3));
        Triangle(base+Vector2D(-4*dy,0),base+Vector2D(0,4*dy),base+Vector2D(4*dy,0),color);
    }
}
}
