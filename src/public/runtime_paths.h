#pragma once

#include <algorithm>
#include <cwchar>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include "runtime_layout.generated.h"

// Resolve the installation or build layout without consulting CWD, PATH or
// existing directories. Callers pass the exact GetModuleFileNameW result and
// buffer capacity, including space for its trailing NUL.
namespace RuntimePaths
{
namespace fs = std::filesystem;

inline bool ValidComponent(std::wstring_view name)
{
    return !name.empty() && name.back() != L'.' && name.back() != L' ' &&
        name.find_first_of(L"<>:\"/\\|?*") == name.npos &&
        std::none_of(name.begin(), name.end(), [](wchar_t c) { return c < 32; });
}

inline std::optional<fs::path> RootFromExecutable(std::wstring_view exe, size_t capacity)
{
    if (exe.empty() || exe.size() >= capacity || exe.find(L'\0') != exe.npos)
        return std::nullopt;
    const fs::path file(exe);
    if (!file.is_absolute() || !file.has_filename() || _wcsicmp(file.extension().c_str(), L".exe") != 0)
        return std::nullopt;
    for (const auto& part : file.relative_path())
        if (!ValidComponent(part.native()))
            return std::nullopt;
    return file.parent_path();
}

// Accept Source module requests both with and without the .dll suffix.
// Use only the final component for matching. Never use the requested
// directory when resolving a bundled name, even for an absolute request.
template<size_t N>
inline const wchar_t* BundledModule(const char* request, const wchar_t* const (&modules)[N])
{
    if (!request || !*request) return nullptr;
    std::string_view name(request);
    name.remove_prefix(name.find_last_of("/\\") + 1);
    if (name.empty() || name.size() >= 256) return nullptr;
    wchar_t base[260]{};
    for (size_t i = 0; i < name.size(); ++i)
    {
        if (static_cast<unsigned char>(name[i]) > 127) return nullptr;
        base[i] = name[i];
    }
    if (name.find('.') == name.npos) wcscat_s(base, L".dll");
    for (const auto* dll : modules)
        if (!_wcsicmp(base, dll)) return dll;
    return nullptr;
}

// Only accept a single DLL basename. Never let an absolute path supplied as
// the last operand of operator/ replace the selected installation directory.
enum class Tree { Installation, Stage };

inline std::optional<fs::path> Module(const fs::path& root, std::wstring_view name,
                                     Tree tree = Tree::Installation)
{
    if (!root.is_absolute() || !ValidComponent(name) || name.size() <= 4)
        return std::nullopt;
    const fs::path file(name);
    if (_wcsicmp(file.extension().c_str(), L".dll") != 0)
        return std::nullopt;
    for (const auto* module : Layout::GameModules)
        if (_wcsicmp(file.c_str(), module) == 0)
            return root / (tree == Tree::Stage ? Layout::StageGameBin : Layout::GameBin) / file;
    return root / (tree == Tree::Stage ? Layout::StageEngineBin : Layout::EngineBin) / file;
}

// Check only modules common to every local game launch. Renderer selection
// and optional services still belong to the engine. Never search legacy bin.
template <typename IsFile>
inline std::optional<fs::path> MissingInstalledModule(const fs::path& root, IsFile isFile)
{
    for (const auto* name : {L"launcher.dll", L"tier0.dll", L"vstdlib.dll", L"steam_api64.dll",
                             L"filesystem_stdio.dll", L"engine.dll", L"client.dll", L"server.dll",
                             L"matchmaking.dll"})
    {
        const auto file = Module(root, name);
        if (!file) return fs::path(name);
        if (!isFile(*file)) return file;
    }
    return std::nullopt;
}
} // namespace RuntimePaths
