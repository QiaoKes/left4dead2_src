-- Future installation layout. Keep the runnable staging directories below
-- unchanged until the launcher and filesystem can switch together.
local runtime_dirs = {
    EngineBin = "bin64", GameBin = "left4dead2/bin64", Game = "left4dead2",
    Packs = "enhanced/packs", Cache = "enhanced/cache", Logs = "enhanced/logs"
}
-- The development tree is selected at build time, never by probing old DLLs.
local stage_dirs = {EngineBin = "bin", GameBin = "left4dead2/bin"}
local game_modules = {client = true, server = true, matchmaking = true}
local redist_files = {"steam_api64.dll", "D3DX9_43.dll", "avformat-62.dll", "avcodec-62.dll",
                      "avutil-60.dll", "swscale-9.dll", "swresample-6.dll"}

rule("runtime.layout")
    on_load(function (target)
        target:add("includedirs", target:autogendir())
    end)
    before_build(function (target)
        local lines = {"#pragma once", "namespace RuntimePaths::Layout {"}
        for _, key in ipairs(table.orderkeys(runtime_dirs)) do
            table.insert(lines, string.format('inline constexpr wchar_t %s[] = L"%s";', key, runtime_dirs[key]))
        end
        for _, key in ipairs(table.orderkeys(stage_dirs)) do
            table.insert(lines, string.format('inline constexpr wchar_t Stage%s[] = L"%s";', key, stage_dirs[key]))
        end
        local names = {}
        for _, key in ipairs(table.orderkeys(game_modules)) do
            table.insert(names, 'L"' .. key .. '.dll"')
        end
        table.insert(lines, "inline constexpr const wchar_t* GameModules[] = {" .. table.concat(names, ", ") .. "};")
        if target:name() == "launcher_install" then
            local modules = {}
            for _, dep in ipairs(target:dep("game_runtime"):orderdeps()) do
                if dep:kind() == "shared" then
                    table.insert(modules, 'L"' .. path.filename(dep:targetfile()) .. '"')
                end
            end
            for _, file in ipairs(redist_files) do
                table.insert(modules, 'L"' .. file .. '"')
            end
            table.sort(modules)
            table.insert(lines, "inline constexpr const wchar_t* BundledModules[] = {" .. table.concat(modules, ", ") .. "};")
        end
        table.insert(lines, "}")
        local header = path.join(target:autogendir(), "runtime_layout.generated.h")
        local contents = table.concat(lines, "\n") .. "\n"
        if not os.isfile(header) or io.readfile(header) ~= contents then
            os.mkdir(target:autogendir())
            io.writefile(header, contents)
        end
    end)
rule_end()

target("win64_redist")
    set_kind("phony")
    on_build(function (target)
        local sdk = path.join(os.projectdir(), "src/lib/win64")
        os.mkdir(target:targetdir())
        for _, file in ipairs(redist_files) do
            local source = path.join(sdk, "bin", file)
            if not os.isfile(source) then
                raise("Missing " .. source .. ". Run src/lib/prepare-win64.ps1 and scripts/prepare-video.ps1 first.")
            end
            os.cp(source, target:targetdir(), {copy_if_different = true})
        end
    end)
target_end()

-- Source loads these modules by filename. They are not all link-time dependencies.
target("game_runtime")
    set_kind("phony")
    set_default(true)
    add_deps("win64_redist", "launcher_main", "engine", "filesystem_stdio", "inputsystem", "materialsystem",
             "shaderapidx11", "shaderapidx9", "stdshader_dx9", "stdshader_dbg", "studiorender", "datacache",
             "vscript", "vgui2", "vguimatsurface", "gameui", "unicode", "soundsystem",
             "soundemittersystem", "vaudio_minimp3", "vaudio_speex", "scenefilecache",
             "matchmaking", "client", "server", "serverbrowser", "valve_avi", {inherit = false})
    if os.isfile(path.join(os.projectdir(), "src/ivp/vendor/ivp/LICENSE")) then
        add_deps("vphysics", {inherit = false})
    else
        on_load(function ()
            raise("Missing IVP and VPhysics. Run src/ivp/prepare-physics.ps1 or configure --game=n.")
        end)
    end
    on_build(function (target)
        local launcher = target:dep("launcher_main")
        local game = path.join(launcher:targetdir(), "game")
        local bin = path.join(game, stage_dirs.EngineBin)
        local modbin = path.join(game, stage_dirs.GameBin)
        import("core.base.json")
        local files, seen = {}, {}
        local function record(file, dir)
            local name = path.filename(file)
            local relative = dir and (dir .. "/" .. name) or name
            local key = relative:lower()
            if seen[key] then raise("Duplicate runtime destination " .. relative) end
            seen[key] = true
            table.insert(files, {path = relative, bytes = os.filesize(file), sha256 = hash.sha256(file)})
        end
        os.mkdir(bin)
        os.mkdir(modbin)
        os.cp(launcher:targetfile(), game)
        record(launcher:targetfile())
        local shaders = path.join(launcher:targetdir(), "shaders", "dx11_sm5.bin")
        os.mkdir(path.join(bin, "shaders"))
        os.cp(shaders, path.join(bin, "shaders", "dx11_sm5.bin"), {copy_if_different = true})
        record(shaders, runtime_dirs.EngineBin .. "/shaders")
        for _, dep in ipairs(target:orderdeps()) do
            if dep:kind() == "shared" then
                local is_game = game_modules[dep:name()]
                os.cp(dep:targetfile(), is_game and modbin or bin)
                record(dep:targetfile(), is_game and runtime_dirs.GameBin or runtime_dirs.EngineBin)
            end
        end
        for _, file in ipairs(redist_files) do
            local source = path.join(launcher:targetdir(), file)
            os.cp(source, bin)
            record(source, runtime_dirs.EngineBin)
        end
        local notice = path.join(os.projectdir(), "src/lib/win64/licenses/FFmpeg-LGPL.txt")
        os.cp(notice, bin)
        record(notice, runtime_dirs.EngineBin)
        table.sort(files, function (a, b) return a.path < b.path end)
        local output = path.join(launcher:targetdir(), "runtime-layout.json")
        io.writefile(output, json.encode({version = 1, directories = runtime_dirs,
                                        staging = stage_dirs, files = files}) .. "\n")
        print("Staged Windows x64 modules in " .. game)
    end)
target_end()
