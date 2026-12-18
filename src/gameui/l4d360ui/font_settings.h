// SPDX-License-Identifier: GPL-3.0-only
// L4D2 Reborn contributors. GPLv3 section 7(b) applies only to authorized
// Reborn contributions. See README.md#attribution-under-gplv3-section-7b.
#pragma once
#include "vgui/user_fonts.h"
#include "vgui/ischeme.h"

extern IGameFonts *GameFonts();

namespace font_ui {
using namespace L4D360UI;
using minimap_ui::Caption;
using minimap_ui::Clone;
using minimap_ui::Layout;

constexpr int PageSize = 10;
constexpr int Weights[] = {0,400,700};
constexpr int Minimums[] = {-1,0,12,16,20,24};
inline int Choices(int menu){ return menu==1 ? 3 : menu==2 ? 4 : 6; }
constexpr const char *Flyouts[] = {"FlmUserFontFace","FlmUserFontWeight","FlmUserFontOutline","FlmUserFontMinimum"};
constexpr const char *Rows[] = {"DrpFontFace","SldFontScale","DrpFontWeight","DrpFontOutline","DrpFontMinimum","BtnDefaults","BtnCancel"};

inline int FaceCount(){
    return GameFonts() ? GameFonts()->Count() : 0;
}
inline int PageCount(){
    return MAX(1,(FaceCount()+PageSize-1)/PageSize);
}

// Clone the active skin's flyout button. The number of controls stays bounded
// even when the player has a large collection of local fonts.
inline KeyValues *BuildFlyout(const char *path,const char *id,KeyValues *loaded,const char *name){
    auto *src=Layout(path,id,loaded);
    auto *bg=src->FindKey("PnlBackground"), *item=src->FindKey("BtnOn");
    if(!bg || !item) return src;
    auto *menu=new KeyValues(path);
    const bool face=!Q_stricmp(name,Flyouts[0]);
    const int count=face ? 1+MIN(PageSize,FaceCount())+int(PageCount()>1) : Choices(!Q_stricmp(name,Flyouts[1]) ? 1 : !Q_stricmp(name,Flyouts[2]) ? 2 : 3);
    const int step=item->GetInt("tall",20);
    const int width=face ? 210 : item->GetInt("wide",150);
    auto *panel=Clone(menu,bg,"PnlBackground");
    panel->SetInt("tall",count*step+5);
    panel->SetInt("wide",width+6);
    for(int i=0;i<count;++i){
        auto *row=Clone(menu,item,CFmtStr("BtnChoice%d",i));
        row->SetInt("ypos",i*step);
        row->SetInt("wide",width);
        row->SetInt("wrap",0);
        row->SetString("disabled_tooltiptext","");
        row->SetString("navUp",CFmtStr("BtnChoice%d",(i+count-1)%count));
        row->SetString("navDown",CFmtStr("BtnChoice%d",(i+1)%count));
        row->SetString("command",CFmtStr("%s_%d",name+3,i));
        Caption(row,L"");
    }
    src->deleteThis();
    return menu;
}

class Settings : public CL4DFrame {
    DECLARE_CLASS_SIMPLE(Settings,CL4DFrame);
    DropDownMenu *menus[4]{};
    SliderControl *scale=nullptr;
    int page=0,face=-1,weight=0,outline=-1,minimum=-1;
    int lastScale=-1,lastTall=0;
    bool zh=minimap_ui::Chinese(),bound=false,valid=false,dirty=true;
    vgui::HFont preview=0,title=0;
    const char *Id() const { return face<0 ? "" : GameFonts()->Id(face); }
    int Percent() const { return clamp(int(scale->GetCurrentValue()+.5f),80,150); }

    void SetPage(int next){
        page=next;
        auto *fly=menus[0]->GetCurrentFlyout();
        const int n=MIN(PageSize,FaceCount()-page*PageSize);
        const bool paged=PageCount()>1;
        // The last slot is a page action, not part of the persisted selection.
        for(int i=0;i<=MIN(PageSize,FaceCount())+int(paged);++i){
            auto *b=fly->FindChildButtonByCommand(CFmtStr("UserFontFace_%d",i));
            if(!b) continue;
            b->SetVisible(i<=n+int(paged));
            b->SetEnabled(i<=n+int(paged));
            if(!i) b->SetText(zh?L"原版":L"Original");
            else if(i<=n){
                wchar_t label[256]{};
                Q_UTF8ToUnicode(GameFonts()->Label(page*PageSize+i-1),label,sizeof(label));
                b->SetText(label);
            }else if(i==n+1 && paged){
                b->SetText(CFmtStr(zh?"更多字体  (%d/%d)":"More fonts  (%d/%d)",page+1,PageCount()));
            }
            if(i<=n+int(paged)){
                const int last=n+int(paged);
                b->SetNavUp(fly->FindChildByName(CFmtStr("BtnChoice%d",i?i-1:last)));
                b->SetNavDown(fly->FindChildByName(CFmtStr("BtnChoice%d",i==last?0:i+1)));
                b->SetNavLeft(b->GetNavUp());
                b->SetNavRight(b->GetNavDown());
            }
        }
        if(paged){
            auto *b=fly->FindChildByName("BtnChoice0");
            if(b) fly->SetTall((n+2)*b->GetTall()+vgui::scheme()->GetProportionalScaledValue(5));
        }
    }
    void SelectFace(int index){
        SetPage(index<0 ? 0 : index/PageSize);
        menus[0]->SetCurrentSelection(CFmtStr("UserFontFace_%d",index<0 ? 0 : 1+index%PageSize));
    }
    void Bind(){
        if(!GameFonts()) return;
        scale=dynamic_cast<SliderControl*>(FindChildByName(Rows[1]));
        if(!scale) return;
        const auto *inherit=zh?L"跟随原版":L"Use scheme";
        const wchar_t *weights[]={inherit,zh?L"常规":L"Regular",zh?L"加粗":L"Bold"};
        const wchar_t *outlines[]={inherit,zh?L"关闭":L"Off",zh?L"细":L"Thin",zh?L"粗":L"Thick"};
        const wchar_t *minimums[]={zh?L"自动":L"Auto",zh?L"关闭":L"Off",L"12 px",L"16 px",L"20 px",L"24 px"};
        for(int i=0;i<4;++i){
            menus[i]=dynamic_cast<DropDownMenu*>(FindChildByName(Rows[i?i+1:0]));
            if(!menus[i] || !menus[i]->GetCurrentFlyout()) return;
            if(i) for(int j=0;j<Choices(i);++j){
                auto *btn=menus[i]->GetCurrentFlyout()->FindChildButtonByCommand(CFmtStr("%s_%d",Flyouts[i]+3,j));
                if(!btn) return;
                btn->SetText(i==1 ? weights[j] : i==2 ? outlines[j] : minimums[j]);
            }
        }
        if(!menus[0]->GetCurrentFlyout()->FindChildButtonByCommand("UserFontFace_0")) return;
        bound=true;
        CGameUIConVarRef saved("cl_font_id");
        int selected=-1;
        for(int i=0;i<FaceCount();++i)
            if(!Q_stricmp(saved.GetString(),GameFonts()->Id(i))) selected=i;
        SelectFace(selected);
        int w=CGameUIConVarRef("cl_font_weight").GetInt();
        menus[1]->SetCurrentSelection(CFmtStr("UserFontWeight_%d",w==700?2:w==400||w==500?1:0));
        menus[2]->SetCurrentSelection(CFmtStr("UserFontOutline_%d",clamp(CGameUIConVarRef("cl_font_outline").GetInt(),-1,2)+1));
        int m=CGameUIConVarRef("cl_font_min_tall").GetInt();
        int slot=0;
        for(int i=0;i<Choices(3);++i) if(m==Minimums[i]) slot=i;
        menus[3]->SetCurrentSelection(CFmtStr("UserFontMinimum_%d",slot));
        if(m!=Minimums[slot]){
            minimum=m;
            if(auto *button=dynamic_cast<L4D360HybridButton*>(menus[3]->FindChildByName("BtnDropButton")))
                button->SetDropdownSelection(CFmtStr("%d px",m));
        }
        scale->SetCurrentValue(CGameUIConVarRef("cl_font_scale").GetFloat(),true);
        menus[0]->NavigateTo();
        m_ActiveControl=menus[0];
    }
public:
    Settings(Panel *parent):BaseClass(parent,"FontSettings"){
        GameUI().PreventEngineHideGameUI();
        SetDeleteSelfOnClose(true);
        SetProportional(true);
        SetUpperGarnishEnabled(true);
        SetLowerGarnishEnabled(true);
        if(GameFonts()) GameFonts()->Refresh();
    }
    ~Settings(){ GameUI().AllowEngineHideGameUI(); }
    void LoadControlSettings(const char *path,const char *id,KeyValues*,KeyValues *conditions) override {
        auto *src=Layout("resource/ui/l4d360ui/multiplayer.res",id,nullptr);
        auto *frame=src->FindKey("Multiplayer"), *back=src->FindKey("BtnCancel");
        auto *toggle=src->FindKey("DrpLanGamesDiscovery"), *fly=src->FindKey("FlmMpLanGames");
        auto *bar=src->FindKey("SldFOV");
        if(!frame||!back||!toggle||!fly||!bar){
            Warning("Fonts: missing Multiplayer.res templates\n");
            src->deleteThis();
            return;
        }
        auto *layout=new KeyValues(path);
        Clone(layout,frame,"FontSettings");
        if(auto *bg=src->FindKey("ImgBackground")) Clone(layout,bg,"ImgBackground");
        const wchar_t *captions[]={zh?L"字体":L"Font",zh?L"字体大小":L"Font size",zh?L"字体粗细":L"Weight",zh?L"文字描边":L"Outline",zh?L"最小字号":L"Min. size"};
        int top=toggle->GetInt("ypos",110),bottom=back->GetInt("ypos",380);
        int step=MAX(20,(bottom-top)/10);
        for(int i=0;i<7;++i){
            auto *row=Clone(layout,i>=5?back:i==1?bar:toggle,Rows[i]);
            row->SetString("navUp",Rows[(i+6)%7]);
            row->SetString("navDown",Rows[(i+1)%7]);
            if(i==6) continue;
            if(i==5){
                Caption(row,zh?L"恢复默认":L"Restore defaults");
                row->SetString("command","Defaults");
                row->SetInt("ypos",bottom-step);
                continue;
            }
            row->SetInt("ypos",top+i*step);
            auto *btn=row->FindKey("BtnDropButton",true);
            Caption(btn,captions[i]);
            if(i==1){
                // Keep changes in the preview until Done. The stock slider
                // otherwise writes its ConVar continuously during a drag.
                if(auto *key=row->FindKey("conCommand")){
                    row->RemoveSubKey(key);
                    key->deleteThis();
                }
                row->SetString("conCommandDefault","cl_font_scale");
                row->SetInt("minValue",80);
                row->SetInt("maxValue",150);
                row->SetInt("stepSize",1);
                if(auto *label=row->FindKey("BtnFOVCurrentValue")){
                    label->SetInt("xpos",213);
                    label->SetInt("wide",54);
                }
            }else{
                auto *name=Flyouts[i?i-1:0];
                auto *list=Clone(layout,fly,name);
                list->SetString("InitialFocus","BtnChoice0");
                btn->SetString("command",name);
                btn->SetInt("wideatopen",205);
            }
        }
        BaseClass::LoadControlSettings(path,id,layout,conditions);
        layout->deleteThis();
        src->deleteThis();
    }
    void OnThink() override {
        BaseClass::OnThink();
        if(!bound) Bind();
        if(!bound) return;
        const int percent=Percent(),tall=vgui::scheme()->GetProportionalScaledValue(14);
        if(!dirty && lastScale==percent && lastTall==tall) return;
        if(auto *label=dynamic_cast<vgui::Label*>(scale->FindChildByName("BtnFOVCurrentValue")))
            label->SetText(CFmtStr("%d%%",percent));
        // VGUI font handles live for the process. Reuse preview handles
        // rather than allocating a handle for each slider tick or dialog.
        static vgui::HFont sample=vgui::surface()->CreateFont();
        preview=sample;
        static vgui::HFont heading=vgui::surface()->CreateFont();
        title=heading;
        valid=GameFonts()->Preview(preview,Id(),percent,weight,outline,minimum,tall,400)
            && GameFonts()->Preview(title,Id(),percent,weight,outline,minimum,
                vgui::scheme()->GetProportionalScaledValue(20),700);
        lastScale=percent;
        lastTall=tall;
        dirty=false;
        Repaint();
    }
    void OnCommand(const char *cmd) override {
        if(!Q_stricmp(cmd,"Back")){ NavigateBack(); return; }
        if(!bound){ BaseClass::OnCommand(cmd); return; }
        if(!Q_stricmp(cmd,"Defaults")){
            SelectFace(-1);
            menus[1]->SetCurrentSelection("UserFontWeight_0");
            menus[2]->SetCurrentSelection("UserFontOutline_0");
            menus[3]->SetCurrentSelection("UserFontMinimum_0");
            scale->SetCurrentValue(100,true);
            return;
        }
        if(!Q_strncmp(cmd,"UserFontFace_",13)){
            const int slot=atoi(cmd+13);
            const int n=MIN(PageSize,FaceCount()-page*PageSize);
            if(slot==n+1 && PageCount()>1){
                SetPage((page+1)%PageCount());
                // Browsing a page must not commit a font.
                if(auto *b=dynamic_cast<L4D360HybridButton*>(menus[0]->FindChildByName("BtnDropButton")))
                    b->SetDropdownSelection(face<0 ? (zh?"原版":"Original") : GameFonts()->Label(face));
                menus[0]->OnCommand(nullptr);
                return;
            }
            if(slot<0 || slot>n) return;
            face=slot ? page*PageSize+slot-1 : -1;
        }else if(!Q_strncmp(cmd,"UserFontWeight_",15)){
            weight=Weights[clamp(atoi(cmd+15),0,2)];
        }else if(!Q_strncmp(cmd,"UserFontOutline_",16)){
            outline=clamp(atoi(cmd+16),0,3)-1;
        }else if(!Q_strncmp(cmd,"UserFontMinimum_",16)){
            minimum=Minimums[clamp(atoi(cmd+16),0,Choices(3)-1)];
        }else{
            BaseClass::OnCommand(cmd);
            return;
        }
        dirty=true;
    }
    Panel *NavigateBack() override {
        if(bound && GameFonts()){
            const int percent=Percent();
            if(GameFonts()->Apply(Id(),percent,weight,outline,minimum)){
                CGameUIConVarRef("cl_font_id").SetValue(Id());
                CGameUIConVarRef("cl_font_scale").SetValue(percent);
                CGameUIConVarRef("cl_font_weight").SetValue(weight);
                CGameUIConVarRef("cl_font_outline").SetValue(outline);
                CGameUIConVarRef("cl_font_min_tall").SetValue(minimum);
                engine->ClientCmd_Unrestricted(VarArgs("host_writeconfig_ss %d",XBX_GetPrimaryUserId()));
            }else{
                Warning("Fonts: could not apply selected font, previous settings retained\n");
            }
        }
        return BaseClass::NavigateBack();
    }
    void PaintBackground() override {
        DrawDialogBackground(nullptr,zh?L"字体设置":L"Font settings",nullptr,
            zh?L"菜单、HUD 和聊天共用。将 TTF 或 OTF 文件放入 left4dead2/fonts，重新打开此页即可选择。"
              :L"Menus, HUD and chat share one font. Add TTF or OTF files to left4dead2/fonts and reopen this page.",nullptr,true);
        if(!bound) return;
        auto *s=vgui::surface();
        int x,y,wide,tall;
        menus[3]->GetBounds(x,y,wide,tall);
        y+=tall+vgui::scheme()->GetProportionalScaledValue(7);
        int height=vgui::scheme()->GetProportionalScaledValue(84);
        s->DrawSetColor(0,0,0,160);
        s->DrawFilledRect(x,y,x+wide,y+height);
        s->DrawSetColor(180,180,180,100);
        s->DrawFilledRectFade(x,y,x+wide,y+2,255,0,true);
        s->DrawFilledRectFade(x,y+height-2,x+wide,y+height,255,0,true);
        auto print=[&](vgui::HFont font,int line,const wchar_t *text,Color col){
            int w,h;
            s->GetTextSize(font,text,w,h);
            s->DrawSetTextFont(font);
            s->DrawSetTextColor(col);
            s->DrawSetTextPos(x+(wide-w)/2,y+line-h/2);
            s->DrawPrintText(text,Q_wcslen(text));
        };
        auto label=vgui::scheme()->GetIScheme(GetScheme())->GetFont("DefaultMedium",true);
        print(valid?title:label,height/5,valid ? (zh?L"完成战役":L"Play campaign") : (zh?L"无法预览此字体":L"Preview unavailable"),Color(188,188,188,255));
        if(valid){
            print(preview,height*54/100,zh?L"[队伍] Ellis：这里有急救包！":L"[Team] Ellis: First aid here!",Color(255,255,255,255));
            print(preview,height*4/5,L"Tag mig hånden   0123456789",Color(255,255,255,255));
        }
    }
    void ApplySchemeSettings(vgui::IScheme *scheme) override {
        BaseClass::ApplySchemeSettings(scheme);
        SetPaintBackgroundEnabled(true);
        SetupAsDialogStyle();
    }
    void TestSelect(){
        if(!bound || !FaceCount()) return;
        int index=0;
        for(int i=0;i<FaceCount();++i)
            if(!Q_strnicmp(GameFonts()->Id(i),"file_",5)){ index=i; break; }
        SetPage(index/PageSize);
        if(auto *b=menus[0]->GetCurrentFlyout()->FindChildButtonByCommand(CFmtStr("UserFontFace_%d",1+index%PageSize))){
            if(!menus[0]->GetCurrentFlyout()->IsVisible()) menus[0]->OnCommand(nullptr);
            b->DoClick();
            Msg("Fonts: selected %s\n",GameFonts()->Id(index));
        }
    }
    void TestStyle(){
        if(!bound) return;
        menus[1]->SetCurrentSelection("UserFontWeight_2");
        menus[2]->SetCurrentSelection("UserFontOutline_2");
        scale->SetCurrentValue(115,true);
    }
};
}
