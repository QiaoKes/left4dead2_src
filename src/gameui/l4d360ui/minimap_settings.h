// SPDX-License-Identifier: GPL-3.0-only
// L4D2 Reborn contributors. GPLv3 section 7(b) applies only to authorized
// Reborn contributions. See README.md#attribution-under-gplv3-section-7b.
#pragma once
#include "vgui/iinput.h"
#include "minimap_ink.h"

namespace minimap_ui {
inline bool Chinese(){
    char lang[64]={};
    engine->GetUILanguage(lang,sizeof(lang));
    return !Q_stricmp(lang,"schinese");
}
struct Option {
    const char* name;
    const wchar_t* en;
    const wchar_t* zh;
    int lo,hi;
};
inline constexpr Option options[]={
    {"cl_minimap_size",L"Size (px)",L"大小（像素）",120,520},
    {"cl_minimap_range",L"Range",L"显示范围",400,4000},
    {"cl_minimap_opacity",L"Opacity %",L"不透明度 %",10,100},
    {"cl_minimap_x",L"Horizontal %",L"水平位置 %",0,100},
    {"cl_minimap_y",L"Vertical %",L"垂直位置 %",0,100},
    {"cl_minimap_enable",L"Enable minimap",L"启用小地图",0,1},
    {"cl_minimap_rotate",L"Rotate with view",L"跟随视角旋转",0,1},
    {"cl_minimap_teammates",L"Show teammates",L"显示队友",0,1},
    {"cl_minimap_route",L"Suggest route",L"显示建议路线",0,1},
    {"cl_minimap_round",L"Map shape",L"地图形状",0,1}
};
class Preview : public vgui::Panel {
    L4D360UI::SliderControl** sliders;
    bool dragging=false;
    int diameter=0;
    radar_ink::Rim rim;
public:
    Preview(Panel* parent,L4D360UI::SliderControl** s)
        :Panel(parent,"MinimapPreview"),sliders(s){}
    ~Preview(){rim.Release();}
    void Paint() override {
        auto* draw=vgui::surface();
        int w,h;
        draw->GetScreenSize(w,h);
        diameter=clamp(int(sliders[0]->GetCurrentValue()*GetWide()/MAX(w,1)),6,MIN(GetWide(),GetTall()));
        int x=(GetWide()-diameter)*sliders[3]->GetCurrentValue()/100;
        int y=(GetTall()-diameter)*sliders[4]->GetCurrentValue()/100;
        // Show the whole viewport, including the stock status and inventory zones.
        using namespace radar_ink;
        int sw=GetWide(),sh=GetTall();
        draw->DrawSetTexture(-1);
        draw->DrawSetColor(19,23,25,238);
        draw->DrawFilledRect(0,0,sw,sh);
        draw->DrawSetColor(168,178,177,140);
        draw->DrawOutlinedRect(0,0,sw,sh);
        draw->DrawSetColor(122,137,143,55);
        for(int i=1;i<4;++i){
            draw->DrawLine(sw*i/4,0,sw*i/4,sh);
            draw->DrawLine(0,sh*i/4,sw,sh*i/4);
        }
        draw->DrawSetColor(204,211,214,185);
        draw->DrawLine(sw/2-4,sh/2,sw/2+4,sh/2);
        draw->DrawLine(sw/2,sh/2-4,sw/2,sh/2+4);
        for(int i=0;i<5;i++){
            int top=sh/3+i*sh/13;
            draw->DrawOutlinedRect(sw-17,top,sw-6,top+sh/16);
        }
        for(int i=0;i<4;i++){
            int start=i==3?sw-sw/5:6+i*sw/7;
            draw->DrawSetColor(180,192,193,165);
            draw->DrawFilledRect(start,sh-18,start+8,sh-7);
            draw->DrawSetColor(143,194,100,195);
            draw->DrawFilledRect(start+9,sh-11,start+sw/8,sh-7);
        }
        int r=diameter/2;
        Vector2D c(x+r,y+r);
        bool round=CGameUIConVarRef("cl_minimap_round").GetBool();
        int alpha=int(sliders[2]->GetCurrentValue()*2.55f);
        Disk(c,r-(r<60?2:3),Color(13,19,22,alpha),64,round);
        rim.Draw(c,r,round);
        auto p=c+Vector2D(.36f*r,-.38f*r);
        auto q=c+Vector2D(-.42f*r,.42f*r);
        Stroke(q,p,r*.22f,Color(116,129,138,alpha));
        Stroke(c,c+Vector2D(.55f*r,.35f*r),r*.14f,Color(116,129,138,alpha));
        if(CGameUIConVarRef("cl_minimap_route").GetBool())
            Stroke(c,p,1,Color(255,208,89,255));
        if(CGameUIConVarRef("cl_minimap_teammates").GetBool()){
            Mate(q,r*.065f,1,0);
            Mate(p,r*.065f,0,0);
        }
        Player(c,Vector2D(0,-1),MAX(3.f,r*.16f));
    }
    void OnCursorMoved(int x,int y) override {
        if(!dragging) return;
        sliders[3]->SetCurrentValue(clamp((x-diameter/2)*100/MAX(1,GetWide()-diameter),0,100),true);
        sliders[4]->SetCurrentValue(clamp((y-diameter/2)*100/MAX(1,GetTall()-diameter),0,100),true);
    }
    void OnMousePressed(vgui::MouseCode code) override {
        if(code!=MOUSE_LEFT) return;
        dragging=true;
        vgui::input()->SetMouseCapture(GetVPanel());
        int x,y;
        vgui::input()->GetCursorPos(x,y);
        ScreenToLocal(x,y);
        OnCursorMoved(x,y);
    }
    void OnMouseReleased(vgui::MouseCode code) override {
        if(!dragging || code!=MOUSE_LEFT) return;
        dragging=false;
        vgui::input()->SetMouseCapture(NULL);
    }
    void OnMouseCaptureLost() override { dragging=false; }
};

using namespace L4D360UI;

// Inherit the active skin, including Workshop replacements. Never alter its
// cached KeyValues or install a replacement for the stock resource.
inline KeyValues* Layout(const char* path,const char* id,KeyValues* loaded){
    if(loaded) return loaded->MakeCopy();
    auto* kv=new KeyValues(path);
    if(id || !kv->LoadFromFile(g_pFullFileSystem,path,"SKIN"))
        kv->LoadFromFile(g_pFullFileSystem,path,id);
    return kv;
}
inline KeyValues* Clone(KeyValues* root,KeyValues* src,const char* name){
    auto* row=src->MakeCopy();
    row->SetName(name);
    row->SetString("fieldName",name);
    root->AddSubKey(row);
    return row;
}
inline void Caption(KeyValues* row,const wchar_t* text){
    char utf8[256];
    Q_UnicodeToUTF8(text,utf8,sizeof(utf8));
    row->SetString("labelText",utf8);
    row->SetString("tooltiptext","");
}
class Settings : public CL4DFrame {
    DECLARE_CLASS_SIMPLE(Settings,CL4DFrame);
    SliderControl* sliders[5]{};
    DropDownMenu* switches[5]{};
    Preview* preview=nullptr;
    int last[5]={-1,-1,-1,-1,-1};
    bool zh=Chinese();
public:
    Settings(Panel* parent):BaseClass(parent,"Minimap"){
        GameUI().PreventEngineHideGameUI();
        SetDeleteSelfOnClose(true);
        SetProportional(true);
        SetUpperGarnishEnabled(true);
        SetLowerGarnishEnabled(true);
    }
    ~Settings(){GameUI().AllowEngineHideGameUI();}
    void LoadControlSettings(const char* path,const char* id,KeyValues*,KeyValues* conditions) override {
        auto* src=Layout("resource/ui/l4d360ui/multiplayer.res",id,nullptr);
        auto* frame=src->FindKey("Multiplayer");
        auto* back=src->FindKey("BtnCancel");
        auto* toggle=src->FindKey("DrpLanGamesDiscovery");
        auto* fly=src->FindKey("FlmMpLanGames");
        auto* bar=src->FindKey("SldFOV");
        if(!frame||!back||!toggle||!fly||!bar){
            Warning("Minimap: missing Multiplayer.res templates\n");
            src->deleteThis();
            return;
        }
        auto* layout=new KeyValues(path);
        Clone(layout,frame,"Minimap");
        if(auto* bg=src->FindKey("ImgBackground")) Clone(layout,bg,"ImgBackground");
        int order[]={5,9,6,7,8,0,1,2,3,4};
        int top=toggle->GetInt("ypos",110);
        int stride=(bar->GetInt("ypos",360)-top)/10;
        int screenW,screenH;
        vgui::surface()->GetScreenSize(screenW,screenH);
        const bool wide=screenW>screenH*1.45f;
        const char* left=wide?"c-280":"c-250";
        for(int j=0;j<10;++j){
            int i=order[j];
            const auto& opt=options[i];
            auto* row=Clone(layout,i<5?bar:toggle,opt.name);
            row->SetString("xpos",left);
            row->SetInt("ypos",top+j*stride);
            row->SetString("navUp",j?options[order[j-1]].name:"BtnCancel");
            row->SetString("navDown",j<9?options[order[j+1]].name:"BtnDefaults");
            auto* btn=row->FindKey("BtnDropButton",true);
            Caption(btn,zh?opt.zh:opt.en);
            if(i<5){
                row->SetInt("minValue",opt.lo);
                row->SetInt("maxValue",opt.hi);
                row->SetInt("stepSize",i==1?50:i==0?5:1);
                row->SetString("conCommand",opt.name);
                if(auto* val=row->FindKey("BtnFOVCurrentValue")){
                    val->SetInt("xpos",222);
                    val->SetInt("wide",46);
                }
            }else{
                CFmtStr name("FlmMinimap%d",i);
                Clone(layout,fly,name);
                btn->SetString("command",name);
            }
        }
        auto* reset=Clone(layout,back,"BtnDefaults");
        Caption(reset,zh?L"恢复默认":L"Restore defaults");
        reset->SetString("command","Defaults");
        reset->SetString("xpos",left);
        reset->SetInt("ypos",top+10*stride);
        reset->SetString("navUp",options[4].name);
        reset->SetString("navDown","BtnCancel");
        auto* done=Clone(layout,back,"BtnCancel");
        done->SetString("xpos",left);
        done->SetString("navUp","BtnDefaults");
        done->SetString("navDown",options[5].name);
        BaseClass::LoadControlSettings(path,id,layout,conditions);
        layout->deleteThis();
        src->deleteThis();
    }
    void BindControls(){
        for(int i=0;i<5;++i){
            sliders[i]=dynamic_cast<SliderControl*>(FindChildByName(options[i].name));
            switches[i]=dynamic_cast<DropDownMenu*>(FindChildByName(options[i+5].name));
            if(!sliders[i] || !switches[i] || !switches[i]->GetCurrentFlyout()) return;
            sliders[i]->Reset();
            auto* fly=switches[i]->GetCurrentFlyout();
            if(fly){
                for(int on=0;on<=1;++on){
                    if(auto* b=fly->FindChildButtonByCommand(on?"MpLanGamesEnabled":"MpLanGamesDisabled"))
                    {
                        if(i==4) b->SetText(zh?(on?L"圆形":L"方形"):(on?L"Circle":L"Square"));
                        b->SetCommand(CFmtStr("MapSwitch%d%d",i,on));
                    }
                }
            }
            switches[i]->SetCurrentSelection(CFmtStr("MapSwitch%d%d",i,int(CGameUIConVarRef(options[i+5].name).GetBool())));
        }
        if(!preview) preview=new Preview(this,sliders);
        switches[0]->NavigateTo();
        m_ActiveControl=switches[0];
    }
    void OnThink() override {
        BaseClass::OnThink();
        if(!preview) BindControls();
        if(!preview) return;
        int w,h;
        vgui::surface()->GetScreenSize(w,h);
        if(w<=0 || h<=0) return;
        int x,y;
        switches[0]->GetPos(x,y);
        int start=x+switches[0]->GetWide()+h/20;
        int width=MIN(h*3/5,GetWide()-start-h/20);
        preview->SetBounds(start,y+switches[0]->GetTall(),MAX(1,width),MAX(1,width*h/w));
        preview->Repaint();
        for(int i=0;i<5;++i){
            int v=int(sliders[i]->GetCurrentValue());
            if(last[i]==v) continue;
            last[i]=v;
            if(auto* label=dynamic_cast<vgui::Label*>(sliders[i]->FindChildByName("BtnFOVCurrentValue")))
                label->SetText(CFmtStr("%d",v));
        }
    }
    void OnCommand(const char* cmd) override {
        if(!Q_stricmp(cmd,"Back")){NavigateBack();return;}
        if(!Q_stricmp(cmd,"Defaults")){
            if(!preview) return;
            for(int i=0;i<5;++i){
                CGameUIConVarRef value(options[i].name), flag(options[i+5].name);
                sliders[i]->SetCurrentValue(float(atof(value.GetDefault())),true);
                switches[i]->SetCurrentSelection(CFmtStr("MapSwitch%d%d",i,int(atoi(flag.GetDefault())!=0)));
            }
            return;
        }
        if(!Q_strncmp(cmd,"MapSwitch",9) && Q_strlen(cmd)==11 && cmd[9]>='0' && cmd[9]<='4' && (cmd[10]=='0'||cmd[10]=='1')){
            int i=cmd[9]-'0';
            CGameUIConVarRef var(options[5+i].name);
            var.SetValue(int(cmd[10]-'0'));
            // SetCurrentSelection already notified this parent.
            return;
        }
        BaseClass::OnCommand(cmd);
    }
    Panel* NavigateBack() override {
        engine->ClientCmd_Unrestricted(VarArgs("host_writeconfig_ss %d",XBX_GetPrimaryUserId()));
        return BaseClass::NavigateBack();
    }
    void PaintBackground() override {
        DrawDialogBackground(nullptr,zh?L"小地图":L"Minimap",nullptr,
            zh?L"调整小地图的显示方式，拖动右侧预览可改变位置。":L"Drag the preview to position your minimap.",nullptr,true);
    }
    void ApplySchemeSettings(vgui::IScheme* scheme) override {
        BaseClass::ApplySchemeSettings(scheme);
        SetPaintBackgroundEnabled(true);
        SetupAsDialogStyle();
    }
};
}
