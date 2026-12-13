#pragma once
#include "vgui_controls/Frame.h"
#include "vgui_controls/Button.h"
#include "materialsystem/dx11_profile.h"

namespace L4D360UI
{
class DX11Options final : public vgui::Frame
{
    DX11Quality::Settings draft = DX11Quality::Resolve(0,-1,-1);
    // VGUI's default button can fire A on both press and release, and
    // Frame handles typed Enter as a separate default-button hotkey.
    class OptionButton final : public vgui::Button
    {
        static bool Confirm(vgui::KeyCode key)
        {
            return GetBaseButtonCode(key) == KEY_XBUTTON_A || key == KEY_ENTER || key == KEY_SPACE;
        }
    public:
        using vgui::Button::Button;
        void OnKeyCodePressed(vgui::KeyCode key) override
        {
            if (!Confirm(key)) return Button::OnKeyCodePressed(key);
            if (IsEnabled()) DoClick();
        }
        void OnKeyCodeTyped(vgui::KeyCode key) override
        {
            if (!Confirm(key) && key != KEY_ESCAPE) Button::OnKeyCodeTyped(key);
        }
        void OnKeyCodeReleased(vgui::KeyCode key) override
        {
            if (!Confirm(key)) Button::OnKeyCodeReleased(key);
        }
    };

    enum { PresetRow, PbrRow, IblRow, GtaoRow, SsgiRow, SsrRow, SmaaRow, Defaults, Cancel, Save, Count };
    vgui::Button *rows[Count];
    vgui::Label *notice;

    void Refresh()
    {
        const wchar_t *levels[] = { L"低", L"中", L"高", L"极高" };
        const auto base = DX11Quality::Resolve(draft.preset,-1,-1);
        const bool custom = draft.pbr != base.pbr || draft.ibl != base.ibl || draft.gtao != base.gtao ||
                            draft.ssgi != base.ssgi || draft.ssr != base.ssr || draft.smaa != base.smaa;
        wchar_t title[96];
        V_snwprintf(title, ARRAYSIZE(title), L"画质预设    %ls%ls", levels[draft.preset], custom ? L"  (自定义)" : L"");
        rows[0]->SetText(title);
        const wchar_t *names[] = { L"增强材质  PBR", L"环境探针  IBL", L"环境遮蔽  GTAO", L"间接光  SSGI", L"屏幕反射  SSR", L"抗锯齿  SMAA" };
        const bool states[] = {draft.pbr,draft.ibl,draft.gtao,draft.ssgi,draft.ssr,draft.smaa != 0};
        for (int i=0; i<6; ++i)
        {
            const wchar_t *state = states[i] ? L"开" : L"关";
            if (i == 5) state = draft.smaa == 2 ? L"Ultra" : (draft.smaa == 1 ? L"High" : L"关");
            V_snwprintf(title, ARRAYSIZE(title), L"%ls    %ls", names[i], state);
            rows[i+1]->SetText(title);
        }
        rows[2]->SetEnabled(draft.pbr);
        rows[5]->SetEnabled(draft.ibl);
    }

public:
    explicit DX11Options(vgui::Panel *parent) : Frame(parent,"DX11Options",false)
    {
        SetDeleteSelfOnClose(true);
        SetSizeable(false);
        SetProportional(false);
        SetSize(440,408);
        SetTitle(L"DX11 画质设置",true);
        DX11Quality::LoadProfile(engine->GetGameDirectory(),draft);
        const char *cmd[] = {"Preset","PBR","IBL","GTAO","SSGI","SSR","SMAA"};
        for (int i=0; i<Defaults; ++i)
        {
            rows[i] = new OptionButton(this,cmd[i],"",this,cmd[i]);
            rows[i]->SetBounds(24,40+i*36,392,30);
        }
        notice = new vgui::Label(this,"Dependency",L"IBL 需要 PBR，SSR 需要 IBL。保存后重启生效。");
        notice->SetBounds(24,294,396,44);
        notice->SetWrap(true);
        rows[Defaults] = new OptionButton(this,"Defaults",L"恢复默认",this,"Defaults");
        rows[Cancel] = new OptionButton(this,"Cancel",L"取消",this,"Close");
        rows[Save] = new OptionButton(this,"Save",L"保存",this,"Save");
        rows[Defaults]->SetBounds(24,352,116,32);
        rows[Cancel]->SetBounds(168,352,116,32);
        rows[Save]->SetBounds(300,352,116,32);
        for (int i=0; i<Count; ++i)
        {
            rows[i]->SetTabPosition(i+1);
            rows[i]->DrawFocusBox(true);
        }
        Refresh();
        MoveToCenterOfScreen();
    }

    void DoModal() override
    {
        Frame::DoModal();
        rows[PresetRow]->RequestFocus();
    }

    void OnKeyCodePressed(vgui::KeyCode key) override
    {
        int direction;
        bool horizontal = false;
        switch (GetBaseButtonCode(key))
        {
        case KEY_ESCAPE: case KEY_XBUTTON_B: case KEY_XBUTTON_BACK:
            Close();
            return;
        case KEY_UP: case KEY_XBUTTON_UP: case KEY_XSTICK1_UP:
            direction = -1; break;
        case KEY_DOWN: case KEY_XBUTTON_DOWN: case KEY_XSTICK1_DOWN:
            direction = 1; break;
        case KEY_LEFT: case KEY_XBUTTON_LEFT: case KEY_XSTICK1_LEFT:
            horizontal = true; direction = -1; break;
        case KEY_RIGHT: case KEY_XBUTTON_RIGHT: case KEY_XSTICK1_RIGHT:
            horizontal = true; direction = 1; break;
        default:
            return Frame::OnKeyCodePressed(key);
        }
        const auto focus = GetCurrentKeyFocus();
        int i = 0;
        while (i < Count && rows[i]->GetVPanel() != focus) ++i;
        if (i == Count) return rows[PresetRow]->RequestFocus();
        if (horizontal && i < Defaults)
        {
            if (i == PresetRow)
                draft = DX11Quality::Resolve((draft.preset + direction + 4) % 4,-1,-1);
            else if (i == SmaaRow)
                draft.smaa = (draft.smaa + direction + 3) % 3;
            else
                return rows[i]->DoClick();
            Refresh();
            return;
        }
        if (horizontal)
            i = Defaults + (i - Defaults + direction + 3) % 3;
        else if (i >= Defaults)
            i = direction > 0 ? PresetRow : SmaaRow;
        else
        {
            do { i = (i + direction + Count) % Count; } while (!rows[i]->IsEnabled());
        }
        rows[i]->RequestFocus();
    }

    void OnCommand(const char *cmd) override
    {
        if (!Q_strcmp(cmd,"Save"))
        {
            if (DX11Quality::SaveProfile(engine->GetGameDirectory(),draft)) Close();
            else notice->SetText(L"无法保存，请检查游戏配置目录的写入权限。");
            return;
        }
        if (!Q_strcmp(cmd,"Defaults")) draft = DX11Quality::Resolve(0,-1,-1);
        else if (!Q_strcmp(cmd,"Preset")) draft = DX11Quality::Resolve((draft.preset+1)%4,-1,-1);
        else if (!Q_strcmp(cmd,"PBR")) draft.pbr = !draft.pbr;
        else if (!Q_strcmp(cmd,"IBL")) draft.ibl = !draft.ibl;
        else if (!Q_strcmp(cmd,"GTAO")) draft.gtao = !draft.gtao;
        else if (!Q_strcmp(cmd,"SSGI")) draft.ssgi = !draft.ssgi;
        else if (!Q_strcmp(cmd,"SSR")) draft.ssr = !draft.ssr;
        else if (!Q_strcmp(cmd,"SMAA")) draft.smaa = (draft.smaa + 1) % 3;
        else return Frame::OnCommand(cmd);
        draft = DX11Quality::Resolve(draft.preset,draft.pbr,draft.ibl,draft.gtao,draft.ssgi,draft.ssr,draft.smaa);
        Refresh();
    }
};
}
