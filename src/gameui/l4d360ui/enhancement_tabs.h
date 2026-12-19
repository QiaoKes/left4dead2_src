// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "vgui_controls/button.h"
#include "vgui/ischeme.h"

namespace enhancement_ui {
using namespace L4D360UI;
struct Tab {
    const char *button;
    const wchar_t *en,*zh;
    WINDOW_TYPE type;
};
inline constexpr Tab tabs[]={
    {"BtnReticle",L"Crosshair",L"准星",WT_RETICLE},
    {"BtnKillMarker",L"Feedback",L"战斗反馈",WT_KILLMARKER},
    {"BtnDetails",L"Sound & stats",L"音效与统计",WT_COMBAT_DETAILS},
    {"BtnMinimap",L"Minimap",L"小地图",WT_MINIMAP},
    {"BtnFonts",L"Fonts",L"字体",WT_FONTSETTINGS}
};
class TabButton : public vgui::Button {
    const wchar_t *caption;
    bool selected;
public:
    TabButton(Panel *parent,const Tab &tab,bool zh,bool active)
        :Button(parent,tab.button,"",parent,tab.button),caption(zh?tab.zh:tab.en),selected(active){
        SetPaintBackgroundEnabled(false);
        SetPaintBorderEnabled(false);
        SetZPos(10);
    }
    void Paint() override {
        auto *s=vgui::surface();
        auto *scheme=vgui::scheme()->GetIScheme(GetScheme());
        auto font=scheme->GetFont("DefaultMedium",true);
        int w,h;
        s->GetTextSize(font,caption,w,h);
        if(w>GetWide()-6){
            font=scheme->GetFont("Default",true);
            s->GetTextSize(font,caption,w,h);
        }
        const bool hover=IsArmed() || HasFocus();
        const int line=MAX(2,GetTall()/16);
        s->DrawSetColor(0,0,0,hover?140:75);
        s->DrawFilledRect(0,0,GetWide(),GetTall());
        if(selected || hover){
            s->DrawSetColor(selected?Color(87,222,208,255):Color(220,230,232,180));
            s->DrawFilledRect(0,GetTall()-line,GetWide(),GetTall());
        }
        s->DrawSetTextFont(font);
        s->DrawSetTextColor(selected?Color(127,246,231,255):hover?Color(255,255,255,255):Color(221,225,226,255));
        s->DrawSetTextPos((GetWide()-w)/2,(GetTall()-h)/2);
        s->DrawPrintText(caption,V_wcslen(caption));
    }
};

// Only one page owns modal input. Replace it without navigating through the caller.
class TabFrame : public CL4DFrame {
    DECLARE_CLASS_SIMPLE(TabFrame,CL4DFrame);
    const WINDOW_TYPE current;
    bool closing=false;
    void SwitchTo(WINDOW_TYPE next){
        if(closing || next==current || !IsVisible()) return;
        auto &base=CL4DBasePanel::GetSingleton();
        vgui::DHANDLE<CL4DFrame> caller;
        caller=GetNavBack();
        if(!caller.Get()) return;
        FlyoutMenu::CloseActiveMenu();
        SavePage();
        CloseWithoutFade();
        if(caller.Get()) base.OpenWindow(next,caller.Get(),true);
    }
protected:
    TabFrame(Panel *parent,const char *name,WINDOW_TYPE page):BaseClass(parent,name),current(page){
        SetDeleteSelfOnClose(true);
        SetProportional(true);
        SetUpperGarnishEnabled(true);
        SetLowerGarnishEnabled(true);
    }
    virtual void SavePage(){
        engine->ClientCmd_Unrestricted(VarArgs("host_writeconfig_ss %d",XBX_GetPrimaryUserId()));
    }
    void SetupTabs(bool zh){
        SetupAsDialogStyle();
        const int width=GetWide(),step=width*62/100/ARRAYSIZE(tabs);
        const int top=vgui::scheme()->GetProportionalScaledValue(19);
        const int height=vgui::scheme()->GetProportionalScaledValue(23);
        for(int i=0;i<ARRAYSIZE(tabs);++i){
            auto *button=FindChildByName(tabs[i].button);
            if(!button) button=new TabButton(this,tabs[i],zh,tabs[i].type==current);
            button->SetBounds(width*28/100+i*step,top,step-MAX(2,height/20),height);
        }
    }
    void OnCommand(const char *cmd) override {
        for(auto &tab:tabs) if(!Q_stricmp(tab.button,cmd)){SwitchTo(tab.type);return;}
        BaseClass::OnCommand(cmd);
    }
    void OnKeyCodePressed(vgui::KeyCode code) override {
        const int key=GetBaseButtonCode(code);
        if(key==KEY_XBUTTON_LEFT_SHOULDER || key==KEY_XBUTTON_RIGHT_SHOULDER ||
           key==KEY_PAGEUP || key==KEY_PAGEDOWN){
            const int dir=key==KEY_PAGEUP || key==KEY_XBUTTON_LEFT_SHOULDER?-1:1;
            const int n=ARRAYSIZE(tabs);
            for(int i=0;i<n;++i) if(tabs[i].type==current){
                SwitchTo(tabs[(i+dir+n)%n].type);
                return;
            }
        }
        BaseClass::OnKeyCodePressed(code);
    }
    Panel *NavigateBack() override {
        if(closing) return nullptr;
        SavePage();
        SetFadeEffectDisableOverride(true);
        return BaseClass::NavigateBack();
    }
    void OnOpen() override {
        GameUI().PreventEngineHideGameUI();
        BaseClass::OnOpen();
    }
    void OnClose() override {
        if(closing) return;
        closing=true;
        // VGUI defers destruction. Releasing Escape there could unlock a newly opened tab.
        GameUI().AllowEngineHideGameUI();
        BaseClass::OnClose();
    }
};
}
