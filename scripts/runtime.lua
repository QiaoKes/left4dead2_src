target("win64_redist")
    set_kind("phony")
    on_build(function (target)
        local sdk = path.join(os.projectdir(), "src/lib/win64")
        os.mkdir(target:targetdir())
        for _, file in ipairs({"steam_api64.dll", "D3DX9_43.dll"}) do
            local source = path.join(sdk, "bin", file)
            if not os.isfile(source) then
                raise("Missing " .. source .. ". Run src/lib/prepare-win64.ps1 first.")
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
             "matchmaking", "client", "server", "serverbrowser", {inherit = false})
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
        local bin = path.join(game, "bin")
        local modbin = path.join(game, "left4dead2", "bin")
        local mod = {client = true, server = true, matchmaking = true}
        os.mkdir(bin)
        os.mkdir(modbin)
        os.cp(launcher:targetfile(), game)
        for _, dep in ipairs(target:orderdeps()) do
            if dep:kind() == "shared" then
                os.cp(dep:targetfile(), mod[dep:name()] and modbin or bin)
            end
        end
        for _, file in ipairs({"steam_api64.dll", "D3DX9_43.dll"}) do
            os.cp(path.join(launcher:targetdir(), file), bin)
        end
        print("Staged Windows x64 modules in " .. game)
    end)
target_end()
