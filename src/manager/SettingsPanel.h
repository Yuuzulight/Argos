#pragma once
#include "EditMode.h"
#include "PackImport.h"
#include <commdlg.h>
#include "ManagerV2Model.h"
#include "drawers/Popup.h"
#include <functional>
namespace argos
{
struct SettingsPanel
{
    enum Id
    {
        ThemeId = 101,
        Scale,
        Tint,
        Profile,
        Games,
        Name,
        Add,
        Toggle,
        Remove,
        Undo,
        Apply,
        Revert,
        Edit,
        Rescue,
        Back,
        Reset,
        Go,
        Calendar,
        Media,
        System,
        ImportPack, ReplaceTaskbar
    };
    packs::Picker pickPack;
    std::filesystem::path skinsRoot;
    drawers::Popup popup;
    HWND host{};
    ManagerV2Model model;
    EditMode edit;
    std::filesystem::path path;
    std::function<void(int)> layout;
    HWND item(int id)
    {
        return GetDlgItem(host, id);
    }
    void create(HWND parent, std::filesystem::path file)
    {
        host = parent;
        pickPack = [parent] {
            std::vector<wchar_t> file(32768);
            OPENFILENAMEW dialog{sizeof(dialog)};
            dialog.hwndOwner = parent;
            dialog.lpstrFilter = L"Argos theme packs (*.argos)\0*.argos\0";
            dialog.lpstrFile = file.data();
            dialog.nMaxFile = DWORD(file.size());
            dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER;
            if (GetOpenFileNameW(&dialog)) return packs::Selection{file.data()};
            return packs::Selection{{}, CommDlgExtendedError()};
        };
        path = file;
        std::error_code ec;
        if (std::filesystem::exists(file, ec) || ec)
            model.load(file);
        else
        {
            model.add(L"ffxiv_dx11.exe");
            model.add(L"MonsterHunterWilds.exe");
            model.acceptDefaults();
        }
        auto control = [&](int id, const wchar_t *title, int x, int y, int w, const wchar_t *type = L"BUTTON",
                           DWORD flags = 0, int h = 32) {
            auto px = [&](int n) { return MulDiv(n, GetDpiForWindow(host), 96); };
            auto hwnd = CreateWindowExW(0, type, title, WS_CHILD | WS_VISIBLE | WS_TABSTOP | flags, px(x), px(y), px(w),
                                        px(h), host, (HMENU)(INT_PTR)id, GetModuleHandleW(nullptr), nullptr);
            SendMessageW(hwnd, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), TRUE);
            return hwnd;
        };
        for (int i = 0; i < 4; i++)
        {
            const wchar_t *labels[] = {L"Theme", L"Scale", L"Tint opacity", L"Layout"};
            control(-1, labels[i], 326 + i * 140, 14, 132, L"STATIC");
            control(ThemeId + i, L"", 326 + i * 140, 36, 132, L"COMBOBOX", CBS_DROPDOWNLIST | WS_VSCROLL, 260);
        }
        auto option = [&](int id, std::wstring text) { SendMessageW(item(id), CB_ADDSTRING, 0, (LPARAM)text.c_str()); };
        for (auto &t : managerThemes)
            option(ThemeId, t.name);
        for (int i = 80; i <= 200; i += 5)
            option(Scale, std::to_wstring(i) + L"%");
        for (int i = 97; i <= 100; i++)
            option(Tint, std::to_wstring(i) + L"%");
        for (auto p : profiles)
            option(Profile, p);
        control(-1, L"Pause widgets while these games are running", 326, 198, 540, L"STATIC");
        control(Games, L"", 326, 226, 548, L"LISTBOX", WS_VSCROLL | WS_BORDER | LBS_NOINTEGRALHEIGHT, 90);
        control(Name, L"", 326, 326, 188, L"EDIT", WS_BORDER | ES_AUTOHSCROLL);
        SendMessageW(item(Name), EM_SETLIMITTEXT, 255, 0);
        control(Add, L"Add game", 520, 326, 88);
        control(Toggle, L"On / Off", 614, 326, 80);
        control(Remove, L"Remove", 700, 326, 86);
        control(Undo, L"Undo", 792, 326, 82);
        control(Edit, L"Edit mode", 326, 380, 100, L"BUTTON", BS_CHECKBOX);
        control(Rescue, L"Bring all widgets on screen", 434, 380, 180);
        control(Back, L"Undo layout", 622, 380, 104);
        control(Reset, L"Restore default skin", 734, 380, 140);
        control(ImportPack, L"Import .argos...", 116, 10, 148);
        control(ReplaceTaskbar, L"Replace Windows taskbar while Argos Bar runs", 326, 424, 540, L"BUTTON", BS_CHECKBOX);
        control(Go, L"Go to field", 326, 520, 126);
        control(Revert, L"Revert", 660, 520, 100);
        control(Apply, L"Apply", 770, 520, 104);
        control(Calendar, L"Calendar", 326, 570, 164);
        control(Media, L"Media", 518, 570, 164);
        control(System, L"System", 710, 570, 164);
        sync();
    }
    void sync()
    {
        auto &p = model.live();
        int indices[] = {p.theme, (p.scale - 80) / 5, p.tint - 97, p.profile};
        for (int i = 0; i < 4; i++)
            SendMessageW(item(ThemeId + i), CB_SETCURSEL, indices[i], 0);
        SendMessageW(item(ReplaceTaskbar), BM_SETCHECK, p.replaceTaskbar, 0);
        EnableWindow(item(Tint), p.theme != 3);
        EnableWindow(item(Apply), model.canApply());
        ShowWindow(item(Go), model.strip() ? SW_SHOW : SW_HIDE);
        SendMessageW(item(Edit), BM_SETCHECK, edit.enabled, 0);
        auto list = item(Games);
        int selected = int(SendMessageW(list, LB_GETCURSEL, 0, 0));
        SendMessageW(list, LB_RESETCONTENT, 0, 0);
        for (auto &g : p.games)
            SendMessageW(list, LB_ADDSTRING, 0, (LPARAM)((g.enabled ? L"On   " : L"Off   ") + g.name).c_str());
        SendMessageW(list, LB_SETCURSEL, std::clamp(selected, 0, (std::max)(0, int(p.games.size()) - 1)), 0);
        InvalidateRect(host, nullptr, FALSE);
    }
    void command(int id, int event)
    {
        if (id == ImportPack && event == BN_CLICKED)
        {
            auto result = packs::importSelected(skinsRoot, pickPack, [&](const packs::Manifest &manifest, size_t count) {
                auto prompt = L"Install " + std::to_wstring(count) + L" skin(s) from this pack?";
                prompt += L"\nRequested actions:";
                if (manifest.requested.empty()) prompt += L" None";
                for (const auto &action : manifest.requested)
                    prompt += L"\n" + std::wstring(action.begin(), action.end());
                return MessageBoxW(host, prompt.c_str(), L"Import pack", MB_YESNO | MB_DEFBUTTON2) == IDYES;
            });
            if (!result.error.empty())
                MessageBoxW(host, result.error.c_str(), L"Import failed", MB_ICONERROR);
            if (result.installed) {
                PostMessageW(host, WM_APP + 78, 0, 0);
                MessageBoxW(host, L"Skins installed. Use the skin list to toggle them.", L"Import complete", MB_OK);
            }
            return;
        }
        if (id >= Calendar && id <= System && event == BN_CLICKED)
        {
            popup.show(item(id), static_cast<drawers::Kind>(id - Calendar), model.live().theme);
            return;
        }
        if (id == ReplaceTaskbar && event == BN_CLICKED) model.replacement(!model.live().replaceTaskbar);
        else if (id >= ThemeId && id <= Profile && event == CBN_SELCHANGE)
        {
            auto index = [&](int n) { return int(SendMessageW(item(n), CB_GETCURSEL, 0, 0)); };
            model.appearance(index(ThemeId), 80 + 5 * index(Scale), 97 + index(Tint), index(Profile));
        }
        else if (id >= Add && id <= Go && event == BN_CLICKED)
        {
            int i = int(SendMessageW(item(Games), LB_GETCURSEL, 0, 0));
            switch (id)
            {
            case Add: {
                wchar_t name[256]{};
                GetWindowTextW(item(Name), name, 256);
                if (model.add(name))
                    SetWindowTextW(item(Name), L"");
                break;
            }
            case Toggle:
                if (i >= 0)
                    model.toggle(i);
                break;
            case Remove:
                if (i >= 0)
                    model.remove(i);
                break;
            case Undo:
                model.undo();
                break;
            case Apply: {
                bool changed = model.applied().profile != model.live().profile;
                if (model.apply(path)) {
                    PostMessageW(host, WM_APP + 78, 0, 0);
                    if (changed && layout) layout(Profile);
                }
            }
            break;
            case Revert:
                model.revert();
                break;
            case Edit:
                edit.toggle();
                if (layout)
                    layout(Edit);
                break;
            case Go:
                if (auto &e = model.strip())
                {
                    auto &t = e->target;
                    SetFocus(item(t == L"Games"    ? Name
                                  : t == L"Scale"  ? Scale
                                  : t == L"Tint"   ? Tint
                                  : t == L"Layout" ? Profile
                                  : t == L"Theme"  ? ThemeId
                                                   : Revert));
                }
                return;
            default:
                if (layout)
                    layout(id);
            }
        }
        else
            return;
        sync();
    }
};
} // namespace argos
