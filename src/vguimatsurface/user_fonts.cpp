// SPDX-License-Identifier: GPL-3.0-only
// L4D2 Reborn contributors. GPLv3 section 7(b) applies only to authorized
// Reborn contributions. See README.md#attribution-under-gplv3-section-7b.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <dwrite.h>
#include <wrl/client.h>
#include "vgui/font_policy.h"
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include "tier1/interface.h"
#include "vgui/isurface.h"
#include "vgui/user_fonts.h"
#include "vgui_surfacelib/fontmanager.h"
#include "user_fonts_internal.h"

namespace
{
using Microsoft::WRL::ComPtr;
using vgui::ISurface;

struct Entry
{
    std::string id, label, face;
    std::wstring path;
};

std::string Utf8(const wchar_t *text)
{
    int length = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
    if (length < 2) return {};
    std::string result(length, '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, -1, result.data(), length, nullptr, nullptr);
    result.pop_back();
    return result;
}

std::string FileId(const std::wstring &file)
{
    // Use a persistent identifier independent of installation path and UI language.
    uint64_t hash = 14695981039346656037ull;
    for (unsigned char byte : Utf8(file.c_str()))
        hash = (hash ^ byte) * 1099511628211ull;
    char id[32];
    V_snprintf(id, sizeof(id), "file_%016llx", static_cast<unsigned long long>(hash));
    return id;
}

// Read the actual Win32 family through DirectWrite. Filenames can be arbitrary,
// including non-ASCII names. Enumeration never registers an unselected file.
std::string ReadFace(IDWriteFactory *factory, IDWriteGdiInterop *interop, const wchar_t *path)
{
    ComPtr<IDWriteFontFile> file;
    if (FAILED(factory->CreateFontFileReference(path, nullptr, &file))) return {};
    BOOL supported = FALSE;
    DWRITE_FONT_FILE_TYPE fileType;
    DWRITE_FONT_FACE_TYPE type;
    UINT32 count = 0;
    if (FAILED(file->Analyze(&supported, &fileType, &type, &count)) || !supported || !count) return {};
    ComPtr<IDWriteFontFace> face;
    IDWriteFontFile *files[] = {file.Get()};
    if (FAILED(factory->CreateFontFace(type, 1, files, 0, DWRITE_FONT_SIMULATIONS_NONE, &face))) return {};
    LOGFONTW lf{};
    return SUCCEEDED(interop->ConvertFontFaceToLOGFONT(face.Get(), &lf)) ? Utf8(lf.lfFaceName) : std::string{};
}

void FindExternal(std::vector<Entry> &entries)
{
    // Only loose local files in the game's fonts directory. Do not load a
    // typeface from a map, an addon VPK, or a server-provided search path.
    wchar_t module[MAX_PATH];
    DWORD n = GetModuleFileNameW(nullptr, module, MAX_PATH);
    if (!n || n >= MAX_PATH) return;
    std::wstring directory(module, n);
    directory.resize(directory.find_last_of(L'\\') + 1);
    directory += L"left4dead2\\fonts";
    DWORD attributes = GetFileAttributesW(directory.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES || !(attributes & FILE_ATTRIBUTE_DIRECTORY) ||
        (attributes & FILE_ATTRIBUTE_REPARSE_POINT)) return;

    ComPtr<IDWriteFactory> factory;
    ComPtr<IDWriteGdiInterop> interop;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
        reinterpret_cast<IUnknown **>(factory.GetAddressOf()))) || FAILED(factory->GetGdiInterop(&interop))) return;
    WIN32_FIND_DATAW data{};
    HANDLE search = FindFirstFileW((directory + L"\\*").c_str(), &data);
    if (search == INVALID_HANDLE_VALUE) return;
    const size_t first = entries.size();
    do
    {
        if (data.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) continue;
        const wchar_t *ext = wcsrchr(data.cFileName, L'.');
        if (!ext || (_wcsicmp(ext, L".ttf") && _wcsicmp(ext, L".otf"))) continue;
        Entry entry;
        entry.path = directory + L"\\" + data.cFileName;
        entry.face = ReadFace(factory.Get(), interop.Get(), entry.path.c_str());
        if (entry.face.empty()) continue;
        entry.id = FileId(data.cFileName);
        entry.label = Utf8(data.cFileName);
        entries.push_back(std::move(entry));
    } while (FindNextFileW(search, &data));
    FindClose(search);
    std::sort(entries.begin()+first, entries.end(), [](const Entry &a, const Entry &b){return a.label < b.label;});
}

struct Registration
{
    std::wstring path;
    ~Registration()
    {
        if (!path.empty()) RemoveFontResourceExW(path.c_str(), FR_PRIVATE, nullptr);
    }
};

struct Style
{
    std::string id, face;
    std::shared_ptr<Registration> resource;
    int percent = 100, weight = 0, outline = -1, minimum = -1;

    bool Same(const char *requested, int scale, int bold, int border, int floor) const
    {
        return requested && id == requested && scale == percent && bold == weight && border == outline && floor == minimum;
    }

    bool Bind(vgui::HFont font, const char *original, int tall, int defaultWeight, int blur, int scanlines,
              int flags, int low, int high) const
    {
        const int size = font_policy::Height(tall, percent, minimum, !face.empty());
        int w = weight ? weight : defaultWeight;
        if (outline >= 0)
        {
            flags &= ~ISurface::FONTFLAG_OUTLINE;
            if (outline) flags |= ISurface::FONTFLAG_OUTLINE;
            if (font_policy::Outline(outline, size) == 2) flags |= CWin32Font::ThickOutline;
        }
        // Keep the scheme's original language-specific fonts behind the user
        // font, including the existing GDI text fallback for CJK.
        auto &manager = FontManager();
        if (!manager.SetFontGlyphSet(font, original, size, w, blur, scanlines, flags, low, high)) return false;
        return face.empty() || manager.PreferUserFace(font, face.c_str(), size, w, blur, scanlines, flags);
    }
};

class GameFonts final : public IGameFonts
{
    std::vector<Entry> entries;
    Style preview;
    bool scanned = false;

    bool Resolve(Style &style, const char *id, int scale, int weight, int outline, int minimum)
    {
        if (minimum < -1 || minimum > 32 || !id || scale < 80 || scale > 150 || outline < -1 || outline > 2 ||
            (weight && weight != 400 && weight != 500 && weight != 700)) return false;
        style.percent = scale;
        style.weight = weight;
        style.outline = outline;
        style.minimum = minimum;
        if (!*id) return true;
        if (!scanned) Refresh();
        for (const auto &entry : entries)
        {
            if (entry.id != id) continue;
            style.id = entry.id;
            style.face = entry.face;
            if (entry.path.empty()) return true;
            if (active.id == id) style.resource = active.resource;
            else if (preview.id == id) style.resource = preview.resource;
            else
            {
                auto resource = std::make_shared<Registration>();
                if (!AddFontResourceExW(entry.path.c_str(), FR_PRIVATE, nullptr)) return false;
                resource->path = entry.path;
                style.resource = std::move(resource);
            }
            return true;
        }
        return false;
    }

public:
    Style active;

    void Refresh() override
    {
        scanned = true;
        entries.clear();
        static const struct { const char *id; const wchar_t *face; } system[] = {
            {"sys_yahei", L"Microsoft YaHei"}, {"sys_yaheiui", L"Microsoft YaHei UI"},
            {"sys_jhenghei", L"Microsoft JhengHei"}, {"sys_simsun", L"SimSun"},
            {"sys_simhei", L"SimHei"}, {"sys_segoe", L"Segoe UI"},
            {"sys_arial", L"Arial"}, {"sys_tahoma", L"Tahoma"}, {"sys_verdana", L"Verdana"}
        };
        HDC dc = CreateCompatibleDC(nullptr);
        if (dc)
        {
            for (const auto &item : system)
            {
                LOGFONTW query{};
                query.lfCharSet = DEFAULT_CHARSET;
                wcscpy_s(query.lfFaceName, item.face);
                bool found = false;
                EnumFontFamiliesExW(dc, &query, [](const LOGFONTW *, const TEXTMETRICW *, DWORD, LPARAM param)
                {
                    *reinterpret_cast<bool *>(param) = true;
                    return 0;
                }, reinterpret_cast<LPARAM>(&found), 0);
                if (found) entries.push_back({item.id, Utf8(item.face), Utf8(item.face), {}});
            }
            DeleteDC(dc);
        }
        FindExternal(entries);
    }

    int Count() override { return int(entries.size()); }
    const char *Id(int i) override { return i>=0 && i<Count() ? entries[i].id.c_str() : ""; }
    const char *Label(int i) override { return i>=0 && i<Count() ? entries[i].label.c_str() : ""; }

    bool Apply(const char *id, int percent, int weight, int outline, int minimum) override
    {
        if (active.Same(id, percent, weight, outline, minimum)) return true;
        Style next;
        if (!Resolve(next, id, percent, weight, outline, minimum)) return false;
        active = std::move(next);
        InvalidateGameFont(0);
        return true;
    }

    bool Preview(unsigned long font, const char *id, int percent, int weight, int outline, int minimum, int tall, int baseWeight) override
    {
        Style next;
        if (!font || !Resolve(next, id, percent, weight, outline, minimum)) return false;
        InvalidateGameFont(font);
        if (!next.Bind(font, "Tahoma", tall, baseWeight, 0, 0, ISurface::FONTFLAG_ANTIALIAS, 0, 0)) return false;
        preview = std::move(next);
        FontManager().ReleaseUnusedFaces();
        return true;
    }
};

GameFonts fonts;
}

EXPOSE_SINGLE_INTERFACE_GLOBALVAR(GameFonts, IGameFonts, GAME_FONTS_INTERFACE_VERSION, fonts);

bool GameFontSet(vgui::HFont font, const char *face, int tall, int weight, int blur, int scanlines,
                 int flags, int low, int high)
{
    const auto &s = fonts.active;
    if (!s.Same("",100,0,-1,-1) && face && *face &&
        !(flags & (ISurface::FONTFLAG_SYMBOL | ISurface::FONTFLAG_BITMAP)) &&
        font_policy::Replace(face))
        return s.Bind(font, face, tall, weight, blur, scanlines, flags, low, high);

    return FontManager().SetFontGlyphSet(font, face, tall, weight, blur, scanlines, flags, low, high);
}

void ShutdownGameFonts()
{
    fonts = GameFonts{};
}
