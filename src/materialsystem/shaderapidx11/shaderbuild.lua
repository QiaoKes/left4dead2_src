-- Embed DXBC in shaderapidx11.dll. No runtime compiler or loose shader path.
rule("dx11.sm5")
    on_load(function (target)
        target:add("includedirs", target:autogendir())
    end)
    before_build(function (target)
        import("core.project.depend")
        import("lib.detect.find_tool")
        local fxc = find_tool("fxc.exe", {envs = target:toolchain("msvc"):runenvs(), norun = true})
        if not fxc then
            raise("shaderapidx11 requires fxc.exe from the Windows SDK (x64).")
        end
        os.mkdir(target:autogendir())
        local lut = path.join(target:autogendir(), "BrdfLut.inc")
        depend.on_changed(function ()
            local generate = import("brdf_lut", {rootdir = target:scriptdir()})
            generate(lut)
        end, {files = {path.join(target:scriptdir(), "brdf_lut.lua")},
              dependfile = target:dependfile(lut), changed = not os.isfile(lut)})
        local function compile(source, entry, profile, preset)
            local input = path.join(target:scriptdir(), source)
            local symbol = entry .. (preset or "")
            local header = path.join(target:autogendir(), symbol .. ".inc")
            local deps = {input, path.join(target:scriptdir(), "shaderbuild.lua"), fxc.program}
            if preset then
                table.insert(deps, path.join(target:scriptdir(), "thirdparty/smaa/SMAA.hlsl"))
            elseif source == "scene_composite.hlsl" or source == "gtao.hlsl" or source == "ssgi.hlsl" or source == "ssr.hlsl" then
                for _, file in ipairs({"lighting_split.hlsli", "reprojection.hlsli", "scene_inputs.hlsli", "scene_debug.hlsli", "gtao_resolve.hlsli", "ssgi_resolve.hlsli"}) do
                    table.insert(deps, path.join(target:scriptdir(), file))
                end
            elseif source == "unlit.hlsl" or source == "post.hlsl" then
                table.insert(deps, path.join(target:scriptdir(), "effect_filters.hlsli"))
                if source == "unlit.hlsl" then
                    table.insert(deps, path.join(target:scriptdir(), "fog.hlsli"))
                end
            elseif source == "world.hlsl" or source == "model.hlsl" then
                table.insert(deps, path.join(target:scriptdir(), "lighting_split.hlsli"))
                table.insert(deps, path.join(target:scriptdir(), "pbr_common.hlsli"))
                table.insert(deps, path.join(target:scriptdir(), "pbr_channels.hlsli"))
                if source == "model.hlsl" then
                    table.insert(deps, path.join(target:scriptdir(), "pbr.hlsli"))
                else
                    table.insert(deps, path.join(target:scriptdir(), "world_channels.hlsli"))
                end
                table.insert(deps, path.join(target:scriptdir(), "flashlight.hlsli"))
                table.insert(deps, path.join(target:scriptdir(), "fog.hlsli"))
            end
            depend.on_changed(function ()
                local args = {"/nologo", "/WX", "/O3", "/Ges", "/T", profile,
                    "/E", entry, "/Vn", "g_" .. symbol, "/Fh", header}
                if preset then table.insert(args, "/DSMAA_PRESET_" .. preset .. "=1") end
                table.insert(args, input)
                os.vrunv(fxc.program, args)
            end, {files = deps,
                  values = {symbol, profile}, dependfile = target:dependfile(header),
                  changed = not os.isfile(header)})
        end
        compile("glow.hlsl", "GlowPS", "ps_5_0")
        compile("clear.hlsl", "ClearVS", "vs_5_0")
        compile("clear.hlsl", "ClearPS", "ps_5_0")
        compile("post.hlsl", "PostVS", "vs_5_0")
        for _, entry in ipairs({"PostCopyPS", "PostLuminancePS", "PostReducePS", "PostExposurePS", "PostBloomPS", "PostBlurPS", "PostCompositePS"}) do
            compile("post.hlsl", entry, "ps_5_0")
        end
        for _, preset in ipairs({"HIGH", "ULTRA"}) do
            compile("post_smaa.hlsl", "PostSmaaEdgePS", "ps_5_0", preset)
            compile("post_smaa.hlsl", "PostSmaaWeightPS", "ps_5_0", preset)
        end
        compile("post_smaa.hlsl", "PostSmaaBlendPS", "ps_5_0", "HIGH")
        compile("unlit.hlsl", "EffectPS", "ps_5_0")
        compile("world.hlsl", "WorldVS", "vs_5_0")
        compile("world.hlsl", "WorldPS", "ps_5_0")
        compile("world.hlsl", "WorldPbrPS", "ps_5_0")
        compile("world.hlsl", "WorldPbrScenePS", "ps_5_0")
        compile("world.hlsl", "WorldScenePS", "ps_5_0")
        compile("model.hlsl", "ModelScenePS", "ps_5_0")
        compile("model.hlsl", "ModelPbrScenePS", "ps_5_0")
        compile("gtao.hlsl", "GtaoPS", "ps_5_0")
        compile("ssgi.hlsl", "SsgiPS", "ps_5_0")
        compile("ssr.hlsl", "SsrPS", "ps_5_0")
        compile("scene_composite.hlsl", "SceneCompositePS", "ps_5_0")
        compile("model.hlsl", "ModelVS", "vs_5_0")
        compile("model.hlsl", "ModelPS", "ps_5_0")
        compile("model.hlsl", "ModelPbrPS", "ps_5_0")
        compile("unlit.hlsl", "UnlitVS", "vs_5_0")
        compile("unlit.hlsl", "UnlitPS", "ps_5_0")
        compile("unlit.hlsl", "UnlitAlphaTestPS", "ps_5_0")
    end)
rule_end()
