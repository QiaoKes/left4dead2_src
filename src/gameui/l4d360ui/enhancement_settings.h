// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "combat_hud_surface.h"
#include "combat_ribbon.h"
#include "combat_sounds.h"
#include "combat_counter.h"
#include "reticle_palette.h"
#include "vgui/ischeme.h"
#include "vgui/isystem.h"

namespace enhancement_ui {
using namespace L4D360UI;
using minimap_ui::Caption;
using minimap_ui::Layout;
using minimap_ui::Clone;

struct Row {
    const char *name;
    const wchar_t *en,*zh;
    int lo,hi;
    const char *flyout=nullptr;
    int presets[3]{-1,-1,-1}; // Minimal, Balanced, Full. Negative means independent.
};
constexpr Row reticle[]={
    {"cl_crosshair_shape",L"Shape",L"样式",0,4,"FlmCombatShape"},
    {"cl_crosshair_adaptive",L"Auto scale",L"随分辨率缩放",0,1,"FlmCombatAdaptive"},
    {"cl_crosshair_dynamic",L"Dynamic",L"动态扩散",0,1,"FlmCombatDynamic"},
    {"cl_crosshair_spread_strength",L"Spread (%)",L"扩散强度 (%)",0,150},
    {"cl_crosshair_dot",L"Center dot",L"中心点",0,1,"FlmCombatDot"},
    {"cl_crosshair_outline",L"Outline",L"描边",0,1,"FlmCombatOutline"},
    {"cl_crosshair_length",L"Length",L"线长",1,32},
    {"cl_crosshair_gap",L"Gap",L"间距",0,32},
    {"cl_crosshair_thickness",L"Thickness",L"粗细",1,5},
    {"cl_crosshair_red",L"Red",L"红",0,255},
    {"cl_crosshair_green",L"Green",L"绿",0,255},
    {"cl_crosshair_blue",L"Blue",L"蓝",0,255},
    {"cl_crosshair_alpha",L"Opacity",L"不透明度",0,255}
};
constexpr Row kills[]={
    {"cl_killmarker_enable",L"Kill feedback",L"击杀反馈",0,1,"FlmCombatEnable"},
    {"FeedbackPreset",L"Feedback preset",L"反馈预设",0,2,"FlmCombatPreset"},
    {"cl_killmarker_hit",L"Hit marker",L"击中反馈",0,1,"FlmCombatHit",{0,1,1}},
    {"cl_killmarker_damage",L"Damage numbers",L"伤害飘字",0,2,"FlmCombatDamage",{0,1,1}},
    {"cl_killmarker_headshot",L"Headshots",L"区分爆头",0,1,"FlmCombatHead",{1,1,1}},
    {"cl_killmarker_size",L"Marker size",L"反馈大小",4,48,nullptr,{9,12,14}},
    {"cl_killmarker_duration",L"Marker duration (ms)",L"反馈持续时间 (毫秒)",100,600,nullptr,{130,190,250}},
    {"cl_killmarker_alpha",L"Marker opacity (%)",L"反馈不透明度 (%)",0,255,nullptr,{217,242,255}},
    {"cl_killmarker_motion",L"Animation",L"反馈动画",0,1,"FlmCombatMotion",{0,1,1}},
    {"cl_killmarker_icons",L"Kill icons",L"击杀图标",0,1,"FlmCombatIcons",{0,1,1}},
    {"cl_killmarker_streak",L"Kill streak",L"连续击杀",0,1,"FlmCombatStreak",{0,0,1}},
    {"cl_killmarker_window",L"Streak window (s)",L"连杀时间 (秒)",1,5,nullptr,{3,3,3}},
    {"cl_killmarker_health",L"Special health ring",L"特感血环",0,1,"FlmCombatHealth",{0,0,1}}
};
constexpr Row details[]={
    {"cl_killmarker_sound",L"Kill sound",L"击杀音效",0,1,"FlmCombatSound",{0,0,1}},
    {"cl_killmarker_common_sound",L"Common kill sound",L"普通感染者击杀音效",0,1,"FlmCombatCommonSound"},
    {"cl_killmarker_hitsound",L"Hit sound",L"击中音效",0,1,"FlmCombatHitSound",{0,0,1}},
    {"cl_killmarker_pack",L"Sound preset",L"音效预设",0,combat_hud::PageSize,"FlmCombatBank"},
    {"cl_killmarker_volume",L"Volume (%)",L"反馈音量 (%)",0,100,nullptr,{50,50,75}},
    {"cl_killmarker_streak_y",L"Streak Y from top (%)",L"连杀提示高度 (%)",combat_hud::RibbonMin,combat_hud::RibbonMax,nullptr},
    {"cl_killmarker_counter",L"Kill totals",L"底部击杀统计",0,1,"FlmCombatCounter",{0,0,1}},
    {"cl_killmarker_counter_y",L"Counter height (%)",L"统计高度 (%)",5,40,nullptr},
    {"cl_killmarker_counter_scale",L"Counter size (%)",L"统计大小 (%)",60,160,nullptr}
};
constexpr int PresetRow=1;
inline int PackCount(){ return combat_hud::packs?combat_hud::packs->Count():0; }
inline int Choices(const char *name){
    if(!Q_stricmp(name,"FlmCombatBank")) return clamp(PackCount(),1,combat_hud::PageSize+1);
    for(const auto &r:reticle) if(r.flyout && !Q_stricmp(name,r.flyout)) return r.hi+1;
    for(const auto &r:details) if(r.flyout && !Q_stricmp(name,r.flyout)) return r.hi+1;
    for(const auto &r:kills) if(r.flyout && !Q_stricmp(name,r.flyout)) return r.hi+1;
    return 0;
}
inline int Value(const char *name){ return CGameUIConVarRef(name).GetInt(); }

class Preview : public vgui::Panel {
    const bool feedback,zh;
    unsigned started=0;
    bool playing=false;
    combat_hud::FeedbackArt killArt[5];
    combat_hud::CounterArt ribbonArt;
    combat_hud::RingMask ring;
    combat_hud::SpreadMotion spreadMotion;
    combat_hud::CounterArt counterArt;
    void Label(const wchar_t *text,int y,Color ink){
        auto *s=vgui::surface();
        auto font=vgui::scheme()->GetIScheme(GetScheme())->GetFont("DefaultMedium",true);
        int w,h;
        s->GetTextSize(font,text,w,h);
        if(w>GetWide()-8) return;
        s->DrawSetTextFont(font);
        s->DrawSetTextColor(ink);
        s->DrawSetTextPos((GetWide()-w)/2,y-h/2);
        s->DrawPrintText(text,Q_wcslen(text));
    }
public:
    Preview(Panel *parent,bool kill,bool chinese):Panel(parent,"CombatPreview"),feedback(kill),zh(chinese){
        SetMouseInputEnabled(feedback);
        SetKeyBoardInputEnabled(false);
        SetPaintBackgroundEnabled(false);
    }
    ~Preview() override { ring.Release(); }
    void Replay(){ started=vgui::system()->GetTimeMillis(); }
    void OnMousePressed(vgui::MouseCode code) override {
        if(feedback && code==MOUSE_LEFT) Replay();
    }
    void Paint() override {
        auto *draw=vgui::surface();
        int w=GetWide(),h=GetTall(),x=w/2,y=h/2;
        const int top=h*17/100,area=h*70/100;
        if(feedback) y=top+area/2;
        draw->DrawSetColor(25,32,35,255);
        draw->DrawFilledRect(0,0,w,h);
        draw->DrawSetColor(77,87,90,255);
        draw->DrawFilledRect(x,0,w,h);
        draw->DrawSetColor(167,175,177,160);
        draw->DrawOutlinedRect(0,0,w,h);
        unsigned now=vgui::system()->GetTimeMillis();
        int ms=int(now%2000);
        combat_hud::Reticle r{Value("cl_crosshair_shape"),Value("cl_crosshair_length"),
            Value("cl_crosshair_gap"),Value("cl_crosshair_thickness"),Value("cl_crosshair_dot")!=0,
            Value("cl_crosshair_outline")!=0 || Value("cl_colorblind")>=1};
        if(r.shape==combat_hud::Stock) r={combat_hud::Cross,8,5,r.thickness,false,Value("cl_colorblind")>=1};
        int screenW,screenH;
        draw->GetScreenSize(screenW,screenH);
        bool adaptive=Value("cl_crosshair_adaptive") && Value("cl_crosshair_shape")!=combat_hud::Stock;
        if(adaptive) r=combat_hud::ScaleReticle(r,screenH);
        float spread=spreadMotion.Update(now*.001f,0,ms>=750 && ms<1100?4.f:0.f,
            !feedback && Value("cl_crosshair_dynamic")?Value("cl_crosshair_spread_strength"):0,adaptive?screenH:1080);
        Color ink(Value("cl_crosshair_red"),Value("cl_crosshair_green"),Value("cl_crosshair_blue"),Value("cl_crosshair_alpha"));
        combat_hud::PaintReticle(draw,r,x,y,spread,ink,&ring);
        if(!feedback) return;

        // Show a nonlethal hit before the four kills when enabled.
        int window=Value("cl_killmarker_window");
        if(!playing){ started=now; playing=true; }
        constexpr int cadence=800;
        const int lead=Value("cl_killmarker_hit")?1:0;
        int elapsed=int((now-started)%((3+lead)*cadence+window*1000+350));
        int index=MIN(elapsed/cadence-lead,3);
        int tier=index<0?4:Value("cl_killmarker_headshot")?index:index&2;
        float age=(elapsed-(index+lead)*cadence)*.001f;
        const wchar_t *english[]={L"Common",L"Headshot",L"Special",L"Special headshot",L"Hit"};
        const wchar_t *chinese[]={L"普通击杀",L"普通感染者爆头",L"特感击杀",L"特感爆头",L"普通命中"};
        Label(zh?chinese[tier]:english[tier],h/10,Color(238,241,240,255));
        const wchar_t *hint=Value("cl_killmarker_enable")?
            (zh?L"点击重播":L"Click to replay"):(zh?L"仅预览 · 实战已关闭":L"Preview only · Disabled in game");
        Label(hint,h*94/100,Color(180,194,198,255));
        int size=Value("cl_killmarker_size");
        int alpha=Value("cl_killmarker_alpha");
        if(Value("cl_killmarker_counter")){
            int cy=top+area*(100-Value("cl_killmarker_counter_y"))/100;
            counterArt.Paint(draw,x,cy,MIN(screenH,w*1080/350),Value("cl_killmarker_counter_scale"),
                alpha,combat_hud::KillTotals{85,2,0});
        }
        bool motion=Value("cl_killmarker_motion")!=0;
        killArt[tier].Draw(draw,x,y,screenH,size,age,tier==4?.225f:Value("cl_killmarker_duration")*.001f,tier,alpha,motion);
        combat_hud::PaintRibbon(ribbonArt,draw,x,top,area,w,screenH,index+1,age,float(window),tier,alpha,motion,
            Value("cl_killmarker_icons")!=0,Value("cl_killmarker_streak")!=0,
            Value("cl_killmarker_streak_y"));
    }
};

class Settings : public enhancement_ui::TabFrame {
    using BaseClass=enhancement_ui::TabFrame;
    const WINDOW_TYPE type;
    const Row *rows;
    const int count;
    const bool zh=minimap_ui::Chinese();
    bool bound=false;
    Preview *preview=nullptr;
    ReticlePalette *palette=nullptr;
    static constexpr int MaxRows=MAX(ARRAYSIZE(details),MAX(ARRAYSIZE(reticle),ARRAYSIZE(kills)));
    SliderControl *bars[MaxRows]{};
    int last[MaxRows]{};
    bool Feedback() const { return type==WT_KILLMARKER || type==WT_COMBAT_DETAILS; }
    const char *Name(int i) const {
        if(i<0) return "BtnCancel";
        if(i<count) return rows[i].name;
        if(type==WT_COMBAT_DETAILS && i==count) return "BtnListen";
        return i==count+int(type==WT_COMBAT_DETAILS)?"BtnDefaults":"BtnCancel";
    }
    const wchar_t *ShapeName(int i) const {
        const wchar_t *en[]={L"Stock",L"Cross",L"T",L"Dot",L"Ring"};
        const wchar_t *cn[]={L"原版",L"十字",L"T 形",L"点",L"圆环"};
        return zh?cn[i]:en[i];
    }
    // SetCurrentSelection synchronously calls the parent, even during initialization.
    bool syncing=false;
    void Select(DropDownMenu *menu,const char *command){
        syncing=true;
        menu->SetCurrentSelection(command);
        syncing=false;
    }
    void UpdatePreset(){
        auto *menu=dynamic_cast<DropDownMenu*>(FindChildByName(Name(PresetRow)));
        if(!menu) return;
        for(int j=0;j<=rows[PresetRow].hi;++j){
            int i=PresetRow+1;
            while(i<count && rows[i].presets[j]==Value(rows[i].name)) ++i;
            if(i!=count) continue;
            bool matches=true;
            for(const auto &r:details)
                if(r.presets[j]>=0 && r.presets[j]!=Value(r.name)){matches=false;break;}
            if(matches){
                Select(menu,CFmtStr("CombatPreset_%d",j));
                return;
            }
        }
        char custom[32];
        Q_UnicodeToUTF8(zh?L"自定义":L"Custom",custom,sizeof(custom));
        Select(menu,custom);
    }
    void ApplyPreset(int index){
        for(const auto &r:details)
            if(r.presets[index]>=0) CGameUIConVarRef(r.name).SetValue(r.presets[index]);
        for(int i=PresetRow+1;i<count;++i){
            const auto &r=rows[i];
            int value=r.presets[index];
            CGameUIConVarRef(r.name).SetValue(value);
            if(bars[i]) bars[i]->Reset();
            else if(auto *menu=dynamic_cast<DropDownMenu*>(FindChildByName(r.name)))
                Select(menu,CFmtStr("%s_%d",r.flyout+3,value));
        }
    }
    int packPage=0;
    void PackPage(DropDownMenu *menu,int page){
        using namespace combat_hud;
        packPage=page;
        auto *fly=menu->GetCurrentFlyout();
        const int n=PageRows(PackCount(),page), pages=PageCount(PackCount());
        const int total=n+int(pages>1);
        for(int i=0;i<Choices("FlmCombatBank");++i){
            auto *b=fly->FindChildButtonByCommand(CFmtStr("CombatBank_%d",i));
            if(!b) return;
            b->SetVisible(i<total);
            b->SetEnabled(i<total);
            if(i>=total) continue;
            if(i<n){
                wchar_t label[128]{};
                Q_UTF8ToUnicode(packs->Label(page*PageSize+i),label,sizeof(label));
                b->SetText(label);
            }else b->SetText(CFmtStr(zh?"更多音效包 (%d/%d)":"More packs (%d/%d)",page+1,pages));
            b->SetNavUp(fly->FindChildByName(CFmtStr("BtnChoice%d",(i+total-1)%total)));
            b->SetNavDown(fly->FindChildByName(CFmtStr("BtnChoice%d",(i+1)%total)));
            b->SetNavLeft(b->GetNavUp());
            b->SetNavRight(b->GetNavDown());
        }
        if(auto *first=fly->FindChildByName("BtnChoice0"))
            fly->SetTall(total*first->GetTall()+vgui::scheme()->GetProportionalScaledValue(5));
    }
    void Bind(){
        const wchar_t *damageEN[]={L"Off",L"Per hit",L"Cumulative"};
        const wchar_t *damageZH[]={L"关闭",L"逐击",L"累计"};
        const wchar_t *presetEN[]={L"Minimal",L"Balanced",L"Full"};
        const wchar_t *presetZH[]={L"极简",L"均衡",L"完整"};
        if(type==WT_KILLMARKER){
            CGameUIConVarRef scale("cl_killmarker_scale");
            if(scale.GetInt()!=100){
                CGameUIConVarRef size("cl_killmarker_size");
                size.SetValue(combat_hud::LegacyMarkerSize(size.GetInt(),scale.GetInt()));
                scale.SetValue(100);
            }
        }
        for(int i=0;i<count;++i){
            const auto &r=rows[i];
            auto *panel=FindChildByName(r.name);
            if(!r.flyout){
                bars[i]=dynamic_cast<SliderControl*>(panel);
                if(!bars[i]) return;
                bars[i]->Reset();
                last[i]=-1;
                continue;
            }
            auto *menu=dynamic_cast<DropDownMenu*>(panel);
            if(!menu || !menu->GetCurrentFlyout()) return;
            if(!Q_stricmp(r.name,"cl_killmarker_pack")){
                if(!PackCount()){ menu->SetEnabled(false); continue; }
                int index=combat_hud::packs->Selected();
                PackPage(menu,index/combat_hud::PageSize);
                Select(menu,CFmtStr("CombatBank_%d",index%combat_hud::PageSize));
                continue;
            }
            for(int j=0;j<=r.hi;++j){
                auto *b=menu->GetCurrentFlyout()->FindChildButtonByCommand(CFmtStr("%s_%d",r.flyout+3,j));
                if(!b) return;
                else if(r.hi==4) b->SetText(ShapeName(j));
                else if(!Q_stricmp(r.name,"cl_killmarker_damage")) b->SetText(zh?damageZH[j]:damageEN[j]);
                else if(r.hi==2) b->SetText(zh?presetZH[j]:presetEN[j]);
                else b->SetText(zh?(j?L"开启":L"关闭"):(j?L"On":L"Off"));
            }
            if(type!=WT_KILLMARKER || i!=PresetRow){
                int value=Value(r.name);
                Select(menu,CFmtStr("%s_%d",r.flyout+3,clamp(value,0,r.hi)));
            }
        }
        if(type==WT_KILLMARKER) UpdatePreset();
        auto *first=FindChildByName(Name(0));
        if(!first) return;
        first->NavigateTo();
        m_ActiveControl=first;
        if(!preview) preview=new Preview(this,Feedback(),zh);
        if(type==WT_RETICLE){
            if(!palette) palette=new ReticlePalette(this,zh);
            auto channel=[&](const char *name){
                return dynamic_cast<SliderControl*>(FindChildByName(name));
            };
            palette->Bind(channel("cl_crosshair_red"),channel("cl_crosshair_green"),channel("cl_crosshair_blue"));
        }
        bound=true;
    }
public:
    Settings(Panel *parent,WINDOW_TYPE page):BaseClass(parent,"Enhancements",page),type(page),
        rows(page==WT_RETICLE?reticle:page==WT_COMBAT_DETAILS?details:kills),
        count(page==WT_RETICLE?ARRAYSIZE(reticle):page==WT_COMBAT_DETAILS?ARRAYSIZE(details):ARRAYSIZE(kills)){
    }
    void LoadControlSettings(const char *path,const char *id,KeyValues*,KeyValues *conditions) override {
        bound=false;
        auto *src=Layout("resource/ui/l4d360ui/multiplayer.res",id,nullptr);
        auto *frame=src->FindKey("Multiplayer"),*back=src->FindKey("BtnCancel");
        auto *toggle=src->FindKey("DrpLanGamesDiscovery"),*fly=src->FindKey("FlmMpLanGames"),*bar=src->FindKey("SldFOV");
        if(!frame || !back || !toggle || !fly || !bar){
            Warning("Enhancements: missing Multiplayer.res templates\n");
            src->deleteThis();
            return;
        }
        auto *layout=new KeyValues(path);
        Clone(layout,frame,GetName());
        if(auto *bg=src->FindKey("ImgBackground")) Clone(layout,bg,"ImgBackground");
        int top=toggle?toggle->GetInt("ypos",110):110, bottom=back->GetInt("ypos",380);
        int screenW,screenH;
        vgui::surface()->GetScreenSize(screenW,screenH);
        const char *left=screenW*3<screenH*5?"c-285":"c-265";
        int end=count+1+int(type==WT_COMBAT_DETAILS);
        for(int i=0;i<=end;++i){
            bool button=i>=count;
            auto *row=Clone(layout,button?back:rows[i].flyout?toggle:bar,Name(i));
            row->SetString("navUp",Name(i-1));
            row->SetString("navDown",Name(i==end?0:i+1));
            row->SetString("xpos",left);
            if(i==end) continue;
            row->SetInt("ypos",top+i*(bottom-top)/end);
            if(i==count && type==WT_COMBAT_DETAILS){
                Caption(row,zh?L"试听下一种音效":L"Preview next sound");
                row->SetString("command",Name(i));
                row->SetInt("wide",260);
            }else if(i>=count){
                Caption(row,zh?L"恢复默认":L"Restore defaults");
                row->SetString("command","Defaults");
            }else{
                const auto &r=rows[i];
                auto *btn=row->FindKey("BtnDropButton",true);
                Caption(btn,zh?r.zh:r.en);
                if(r.flyout){
                    Clone(layout,fly,r.flyout)->SetString("InitialFocus","BtnChoice0");
                    btn->SetString("command",r.flyout);
                }else{
                    row->SetInt("minValue",r.lo);
                    row->SetInt("maxValue",r.hi);
                    row->SetInt("stepSize",r.hi==600?10:1);
                    row->SetString("conCommand",r.name);
                    if(auto *value=row->FindKey("BtnFOVCurrentValue")){
                        value->SetInt("xpos",222);
                        value->SetInt("wide",46);
                    }
                }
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
        int x,y;
        auto *first=FindChildByName(Name(0));
        first->GetPos(x,y);
        int start=x+first->GetWide()+GetTall()/28;
        int width=MAX(1,MIN(GetTall()/2,GetWide()-start-GetTall()/28));
        if(palette){
            int bx,by;
            auto *done=FindChildByName("BtnCancel");
            done->GetPos(bx,by);
            int available=by+done->GetTall()-y;
            int height=available/3, gap=MAX(4,available/35);
            preview->SetBounds(start,y,width,height);
            palette->SetBounds(start,y+height+gap,width,available-height-gap);
            palette->Sync();
        }else preview->SetBounds(start,y,width,GetTall()*2/5);
        preview->Repaint();
        bool changed=false;
        for(int i=0;i<count;++i){
            if(!bars[i]) continue;
            int value=int(bars[i]->GetCurrentValue());
            if(last[i]==value) continue;
            last[i]=value;
            changed=true;
            if(auto *label=dynamic_cast<vgui::Label*>(bars[i]->FindChildByName("BtnFOVCurrentValue")))
                label->SetText(type==WT_KILLMARKER && rows[i].hi==255
                    ?CFmtStr("%d%%",(value*100+127)/255):CFmtStr("%d",value));
        }
        if(changed && type==WT_KILLMARKER){ UpdatePreset(); preview->Replay(); }
    }
    void OnCommand(const char *command) override {
        if(syncing) return;
        if(!Q_stricmp(command,"Back")){NavigateBack();return;}
        if(type==WT_COMBAT_DETAILS && !Q_stricmp(command,"BtnListen")){
            engine->ClientCmd_Unrestricted("cl_killmarker_preview");
            return;
        }else if(!Q_stricmp(command,"Defaults")){
            if(type==WT_KILLMARKER) ApplyPreset(1);
            for(int i=0;i<count;++i){
                if(type==WT_KILLMARKER && i==PresetRow) continue;
                CGameUIConVarRef var(rows[i].name);
                if(!Q_stricmp(rows[i].name,"cl_killmarker_pack")) var.SetValue(var.GetDefault());
                else var.SetValue(atoi(var.GetDefault()));
            }
            bound=false;
            return;
        }else if(type==WT_COMBAT_DETAILS && !Q_strncmp(command,"CombatBank_",11)){
            using namespace combat_hud;
            if(!PackCount()) return;
            int slot=atoi(command+11), n=PageRows(PackCount(),packPage);
            auto *menu=dynamic_cast<DropDownMenu*>(FindChildByName("cl_killmarker_pack"));
            if(!menu) return;
            if(slot==n && PageCount(PackCount())>1){
                PackPage(menu,(packPage+1)%PageCount(PackCount()));
                // The previous page action may now be a hidden row. Focus a visible item
                // without committing it, and keep the user's current label on the button.
                Select(menu,"CombatBank_0");
                if(auto *b=dynamic_cast<L4D360HybridButton*>(menu->FindChildByName("BtnDropButton")))
                    b->SetDropdownSelection(packs->Label(packs->Selected()));
                menu->OnCommand(nullptr);
            }else if(slot>=0 && slot<n){
                CGameUIConVarRef("cl_killmarker_pack").SetValue(packs->Id(packPage*PageSize+slot));
            }
            return;
        }else if(!Q_strncmp(command,"Combat",6)){
            for(int i=0;i<count;++i) if(rows[i].flyout)
                for(int j=0;j<=rows[i].hi;++j)
                    if(!Q_strcmp(command,CFmtStr("%s_%d",rows[i].flyout+3,j))){
                        if(type==WT_KILLMARKER && i==PresetRow) ApplyPreset(j);
                        else CGameUIConVarRef(rows[i].name).SetValue(j);
                        if(type==WT_KILLMARKER && preview){ UpdatePreset(); preview->Replay(); }
                        return;
                    }
        }
        BaseClass::OnCommand(command);
    }
    void PaintBackground() override {
        const wchar_t *title=zh?L"增强设置":L"Enhancements";
        const wchar_t *help=zh?L"选择需要调整的功能。":L"Choose a feature to customize.";
        if(type==WT_RETICLE) help=zh?L"拖动右侧色盘和色相条选色，或点击常用色块。左侧滑块可微调颜色。":L"Drag the color field and hue bar or pick a swatch. Fine-tune RGB with the sliders.";
        if(type==WT_KILLMARKER) help=zh?L"选择预设后可逐项微调。完整预设包含击杀音效，切换预设不改变总开关。":L"Fine-tune any preset. Full includes sound. Presets keep the master switch unchanged.";
        if(type==WT_COMBAT_DETAILS) help=zh?L"连杀高度从顶部计算，统计高度从底部计算。":L"Streak height is measured from the top, counter height from the bottom.";
        DrawDialogBackground(nullptr,title,nullptr,help,nullptr,true);
    }
    void ApplySchemeSettings(vgui::IScheme *scheme) override {
        BaseClass::ApplySchemeSettings(scheme);
        SetPaintBackgroundEnabled(true);
        SetupTabs(zh);
    }
};
}
