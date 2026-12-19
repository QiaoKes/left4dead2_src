// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "mathlib/mathlib.h"
#include "vgui/iinput.h"
#include "vgui/ischeme.h"
#include "vgui/isurface.h"
#include "vgui_controls/panel.h"
#include "vslidercontrol.h"

namespace enhancement_ui {
class ReticlePalette : public vgui::Panel {
    using Slider=L4D360UI::SliderControl;
    Slider *channels[3]{};
    Vector hsv{0,0,1};
    int rgb[3]={-1,-1,-1};
    enum Drag { None, Field, Hue } drag=None;
    const bool zh;
    int hover=-1;
    struct Preset { int color; const wchar_t *en,*cn; };
    static constexpr Preset presets[]={
        {0xffffff,L"White",L"纯白"},{0xff0000,L"Red",L"纯红"},
        {0xffff00,L"Yellow",L"亮黄"},{0x00ff00,L"Green",L"纯绿"},
        {0x00ffff,L"Cyan",L"亮青"},{0x0080ff,L"Blue",L"亮蓝"},
        {0xff00ff,L"Magenta",L"洋红"},{0x8ab6dc,L"Stock",L"原版浅蓝"},
        {0xff394f,L"Coral",L"珊瑚红"},{0xff9330,L"Orange",L"亮橙"},
        {0xffed38,L"Lemon",L"柠檬黄"},{0x66ff24,L"Lime",L"荧光绿"},
        {0x00ffe1,L"Mint",L"薄荷青"},{0x41baff,L"Sky",L"天蓝"},
        {0xaf75ff,L"Violet",L"紫罗兰"},{0xff53c4,L"Pink",L"亮粉"}
    };
    struct Layout {
        static constexpr int cols=ARRAYSIZE(presets)/2;
        int pad, width, fieldTop, fieldBottom, hueTop, hueBottom, swatchTop, swatchBottom;
        int Left(int i) const { return pad+(width+pad/2)*(i%cols)/cols; }
        int Right(int i) const { return pad+(width+pad/2)*(i%cols+1)/cols-pad/2; }
        int Top(int i) const { return i<cols?swatchTop:(swatchTop+swatchBottom+pad/2)/2; }
        int Bottom(int i) const { return i<cols?Top(cols)-pad/2:swatchBottom; }
        int Hit(int x,int y) const {
            for(int i=0;i<ARRAYSIZE(presets);++i)
                if(y>=Top(i) && y<Bottom(i) && x>=Left(i) && x<Right(i)) return i;
            return -1;
        }
    };
    Layout Bounds(){
        const int h=GetTall(),pad=MAX(4,h/28);
        return {pad,GetWide()-2*pad,h/6,h*56/100,h*62/100,h*68/100,h*74/100,h-pad};
    }
    static Color FromHSV(const Vector &color){
        Vector v;
        HSVtoRGB(color,v);
        return Color(int(v.x*255+.5f),int(v.y*255+.5f),int(v.z*255+.5f),255);
    }
    void Write(Color c){
        for(int i=0;i<3;++i){
            rgb[i]=c[i];
            // SliderControl also updates the archived cvar, without playing a tick.
            channels[i]->SetCurrentValue(float(rgb[i]),true);
        }
        Repaint();
    }
    void Move(int x,int y){
        Layout b=Bounds();
        if(drag==None || b.width<2 || b.fieldBottom<=b.fieldTop+1) return;
        float u=clamp(float(x-b.pad)/(b.width-1),0.f,1.f);
        if(drag==Field){
            hsv.y=u;
            hsv.z=1.f-clamp(float(y-b.fieldTop)/(b.fieldBottom-b.fieldTop-1),0.f,1.f);
        }else{
            hsv.x=360.f*u;
        }
        Write(FromHSV(hsv));
    }
public:
    ReticlePalette(Panel *parent,bool chinese):Panel(parent,"ReticlePalette"),zh(chinese){
        SetPaintBackgroundEnabled(false);
        SetMouseInputEnabled(true);
        SetKeyBoardInputEnabled(false);
    }
    void Bind(Slider *red,Slider *green,Slider *blue){
        channels[0]=red;
        channels[1]=green;
        channels[2]=blue;
        SetVisible(red && green && blue);
        Sync();
    }
    void Sync(){
        if(!IsVisible() || drag!=None) return;
        int r=int(channels[0]->GetCurrentValue()),g=int(channels[1]->GetCurrentValue()),b=int(channels[2]->GetCurrentValue());
        if(r==rgb[0] && g==rgb[1] && b==rgb[2]) return;
        rgb[0]=r; rgb[1]=g; rgb[2]=b;
        Vector next;
        RGBtoHSV(Vector(r/255.f,g/255.f,b/255.f),next);
        // Black has no saturation, and greys have no hue. Keep the last
        // chosen axes so leaving the edge does not jump back to red.
        if(next.x>=0) hsv.x=next.x;
        if(next.z>0) hsv.y=next.y;
        hsv.z=next.z;
        Repaint();
    }
    void OnMousePressed(vgui::MouseCode code) override {
        if(code!=MOUSE_LEFT) return;
        int x,y;
        vgui::input()->GetCursorPos(x,y);
        ScreenToLocal(x,y);
        Layout b=Bounds();
        if(x<b.pad || x>=b.pad+b.width) return;
        int i=b.Hit(x,y);
        if(i>=0){
            int c=presets[i].color;
            Write(Color(c>>16,(c>>8)&255,c&255,255));
            rgb[0]=-1;
            Sync();
            return;
        }
        if(y>=b.fieldTop && y<b.fieldBottom) drag=Field;
        else if(y>=b.hueTop-b.pad/2 && y<b.hueBottom+b.pad/2) drag=Hue;
        else return;
        vgui::input()->SetMouseCapture(GetVPanel());
        Move(x,y);
    }
    void OnCursorMoved(int x,int y) override {
        int next=drag==None?Bounds().Hit(x,y):-1;
        if(next!=hover){ hover=next; Repaint(); }
        Move(x,y);
    }
    void OnCursorExited() override { hover=-1; Repaint(); }
    void OnMouseReleased(vgui::MouseCode code) override {
        if(code!=MOUSE_LEFT || drag==None) return;
        drag=None;
        vgui::input()->SetMouseCapture(NULL);
    }
    void OnMouseCaptureLost() override { drag=None; }
    void Paint() override {
        auto *s=vgui::surface();
        Layout b=Bounds();
        if(b.width<32 || GetTall()<60 || rgb[0]<0) return;
        int l=b.pad,r=l+b.width,t=b.fieldTop,d=b.fieldBottom;
        s->DrawSetColor(19,24,27,244);
        s->DrawFilledRect(0,0,GetWide(),GetTall());
        int selected=(rgb[0]<<16)|(rgb[1]<<8)|rgb[2];
        int shown=hover>=0?presets[hover].color:selected;
        const wchar_t *name=zh?L"自定义":L"Custom";
        for(const auto &p:presets) if(p.color==shown) name=zh?p.cn:p.en;
        s->DrawSetColor(shown>>16,(shown>>8)&255,shown&255,255);
        s->DrawFilledRect(l,b.pad,l+2*b.pad,t-b.pad);
        wchar_t hex[16];
        V_snwprintf(hex,ARRAYSIZE(hex),L"#%06X",shown);
        auto font=vgui::scheme()->GetIScheme(GetScheme())->GetFont("DefaultMedium",true);
        int textW,textH;
        s->GetTextSize(font,hex,textW,textH);
        if(textW+3*b.pad<=b.width){
            s->DrawSetTextFont(font);
            s->DrawSetTextColor(238,242,245,255);
            s->DrawSetTextPos(l+3*b.pad,(t-textH)/2);
            s->DrawPrintText(hex,7);
            int nameW,nameH;
            s->GetTextSize(font,name,nameW,nameH);
            if(nameW+textW+4*b.pad<=b.width){
                s->DrawSetTextPos(r-nameW,(t-nameH)/2);
                s->DrawPrintText(name,int(wcslen(name)));
            }
        }
        // Three GPU-interpolated layers form the saturation/value plane.
        s->DrawSetColor(FromHSV(Vector(hsv.x,1,1)));
        s->DrawFilledRect(l,t,r,d);
        s->DrawSetColor(255,255,255,255);
        s->DrawFilledRectFade(l,t,r,d,255,0,true);
        s->DrawSetColor(0,0,0,255);
        s->DrawFilledRectFade(l,t,r,d,0,255,false);
        for(int i=0;i<6;++i){
            int a=l+b.width*i/6,z=l+b.width*(i+1)/6;
            s->DrawSetColor(FromHSV(Vector(i*60.f,1,1)));
            s->DrawFilledRect(a,b.hueTop,z,b.hueBottom);
            s->DrawSetColor(FromHSV(Vector((i+1)*60.f,1,1)));
            s->DrawFilledRectFade(a,b.hueTop,z,b.hueBottom,0,255,true);
        }
        int x=l+int(hsv.y*(b.width-1)+.5f),y=t+int((1-hsv.z)*(d-t-1)+.5f);
        int h=l+int(hsv.x/360*(b.width-1)+.5f),radius=MAX(3,b.pad*2/3);
        int line=MAX(1,b.pad/5);
        for(int j=0;j<=line;++j){
            if(j==0) s->DrawSetColor(10,13,15,255);
            else s->DrawSetColor(255,255,255,255);
            s->DrawOutlinedCircle(x,y,radius-j,32);
            s->DrawOutlinedRect(h-radius/2+j,b.hueTop-line*2+j,h+radius/2+1-j,b.hueBottom+line*2-j);
        }
        for(int i=0;i<ARRAYSIZE(presets);++i){
            int c=presets[i].color,a=b.Left(i),z=b.Right(i);
            s->DrawSetColor(c>>16,(c>>8)&255,c&255,255);
            s->DrawFilledRect(a,b.Top(i),z,b.Bottom(i));
            if(selected==c || hover==i){
                s->DrawSetColor(255,255,255,selected==c?255:150);
                s->DrawOutlinedRect(a-line-1,b.Top(i)-line-1,z+line+1,b.Bottom(i)+line+1);
            }
        }
    }
};
}
