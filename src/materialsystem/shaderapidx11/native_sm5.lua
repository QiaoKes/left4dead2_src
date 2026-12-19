-- Only FXC at build time produces DXBC. The DLL and render_tests share
-- one archive of compiled PC shader permutations through dx11_sm5.
rule("dx11.sm5")
    on_load(function (target)
        target:add("includedirs", target:autogendir())
    end)
    before_build(function (target)
        local archive = path.join(target:targetdir(), "shaders", "dx11_sm5.bin")
        -- Only the release packaging job restores an exact input-key match.
        -- The package preflight still checks the archive structure and SHA-256.
        if os.getenv("L4D2_CI_SM5_HIT") == "true" and is_mode("release") and os.isfile(archive) then
            print("Reusing cached DX11 shader archive")
            return
        end
        import("core.project.depend")
        import("core.base.option")
        import("async.runjobs")
        import("lib.detect.find_tool")
        local fxc = find_tool("fxc.exe", {envs = target:toolchain("msvc"):runenvs(), norun = true})
        if not fxc then raise("DX11 requires Windows SDK fxc.exe to compile SM5 variants.") end
        local root = path.join(os.projectdir(), "src/materialsystem")
        local dir = path.join(root, "shaderapidx11")
        local outdir = target:autogendir()
        local output = path.join(outdir, "native_sm5_table.h")
        local packer = path.join(os.projectdir(), "scripts", "shader_pack.py")
        local inputs = {packer, output}
        os.mkdir(outdir)
        -- A gameplay edit should not reconstruct the entire permutation table.
        -- Record actual transitive includes and formula inputs during generation.
        import("core.base.json")
        local stamp = path.join(outdir, "sm5-inputs.json")
        local sources = {[packer] = true, [fxc.program] = true}
        for _, file in ipairs(os.files(path.join(dir, "native_sm5*.lua"))) do
            sources[file] = true
        end
        if not target:is_rebuilt() and os.isfile(stamp) and os.isfile(output) and os.isfile(archive) then
            local saved = json.loadfile(stamp)
            local matches = saved and saved.files and saved.archive == hash.sha256(archive)
            if matches then
                for file in pairs(sources) do
                    if not saved.files[file] then matches = false break end
                end
                for file, digest in pairs(saved.files) do
                    if not os.isfile(file) or hash.sha256(file) ~= digest then matches = false break end
                end
                if matches then return end
            end
        end
        local jobs, symbols = {}, {}
        local includes, rows, known, compiled, byKey = {}, {}, {}, {}, {}

        -- Read the generated GetIndex arithmetic, not the ordinal in a
        -- reduced permutation set. Static offsets include the dynamic stride.
        local function weights(program)
            local inc = path.join(root, "stdshaders/fxctmp9", program .. ".inc")
            sources[inc] = true
            local text = io.readfile(inc)
            local result = {}
            for expression in text:gmatch("return%s+([^;]+);") do
                local terms, found = {}, false
                for weight, key in expression:gmatch("(%d+)%s*%*%s*m_n([%w_]+)") do
                    terms[key] = tonumber(weight)
                    found = true
                end
                if not found and expression ~= "0" then raise("Unknown GetIndex in " .. inc) end
                table.insert(result, terms)
            end
            if #result ~= 2 then raise("Unexpected GetIndex format in " .. inc) end
            return result
        end

        local function emit(family, vertex, programs, dimensions, accept, kind, catalog)
            local source = path.join(dir, "sm5", family .. ".hlsl")
            local profile = vertex and "vs_5_0" or "ps_5_0"
            local dependencies, visited = {fxc.program}, {}
            local function includeFile(file)
                if visited[file] then return end
                visited[file] = true
                sources[file] = true
                table.insert(dependencies, file)
                for name in io.readfile(file):gmatch('#include%s+"([^"]+)"') do
                    includeFile(path.join(path.directory(file), name))
                end
            end
            includeFile(source)
            local combos = {}
            local function variant()
                -- Frozen common_ps_fxc.h:37 excludes these detail modes even
                -- for PS20b/30; the same skip is copied into fxctmp9/*.inc.
                local mode = combos.DETAIL_BLEND_MODE
                if not vertex and (mode == 1 or mode == 4 or mode == 6) then return end
                if accept and not accept(combos) then return end
                local definitions = vertex and {"VERTEX_STAGE=1"} or {}
                if kind then table.insert(definitions, kind .. "=1") end
                if catalog then table.insert(definitions, "OFFLINE_COMBOS=1") end
                for _, dim in ipairs(dimensions) do
                    local key = dim[1]
                    -- Only collapse dimensions proven dead for this subset.
                    local alias = dim.alias
                    if type(alias) == "function" then alias = alias(combos) end
                    if not alias then table.insert(definitions, key .. "=" .. combos[key]) end
                end
                table.sort(definitions)
                local identity = family .. profile .. table.concat(definitions, ",")
                local symbol = compiled[identity]
                if not symbol then
                    -- Stable symbols avoid rebuilding unrelated shaders on insertion.
                    symbol = "sm5_" .. hash.strhash64(identity)
                    if symbols[symbol] then raise("SM5 symbol collision for " .. identity) end
                    symbols[symbol] = true
                    local header = path.join(outdir, symbol .. ".h")
                    table.insert(inputs, header)
                    local args = {"/nologo", "/WX", "/O3", "/Ges", "/T", profile, "/E", "main",
                                  "/Vn", symbol, "/Fh", header}
                    for _, define in ipairs(definitions) do
                        table.insert(args, "/D")
                        table.insert(args, define)
                    end
                    table.insert(args, source)
                    -- Do not queue a scheduler task for every up-to-date
                    -- variant. Only a successful FXC invocation updates its cache.
                    local cache = target:dependfile(header)
                    if target:is_rebuilt() or not os.isfile(header) or
                       depend.is_changed(depend.load(cache) or {}, {
                           files = dependencies, values = args, lastmtime = os.mtime(cache), timecache = true
                       }) then
                        table.insert(jobs, function ()
                            os.vrunv(fxc.program, args)
                            depend.save({files = dependencies, values = args}, cache)
                        end)
                    end
                    table.insert(includes, '#include "' .. symbol .. '.h"')
                    compiled[identity] = symbol
                end
                if catalog then
                    local program = programs[1]
                    for fixed, mask in catalog:gmatch("(%d+):(%d+)") do
                        local static, bits, dynamic = tonumber(fixed), tonumber(mask), 0
                        while bits > 0 do
                            if bits % 2 == 1 then
                                local key = string.format("%d:%s!:%010d:%010d", vertex and 1 or 0, program, static, dynamic)
                                -- Retain the specialized programs for the original hot paths.
                                if not byKey[key] then
                                    table.insert(rows, key)
                                    local color = combos.VERTEXCOLOR == 1 or combos.VERTEXALPHATEXBLENDFACTOR == 1
                                    byKey[key] = string.format('    {%s, "%s", %d, %d, {%s, sizeof(%s), %s}},',
                                        tostring(vertex), program, static, dynamic, symbol, symbol, tostring(color))
                                end
                            end
                            dynamic = dynamic + 1
                            bits = math.floor(bits / 2)
                        end
                    end
                    return
                end
                for _, program in ipairs(programs) do
                    local formula = known[program]
                    if not formula then
                        formula = weights(program)
                        known[program] = formula
                    end
                    local static, dynamic = 0, 0
                    for key, value in pairs(combos) do
                        if formula[1][key] then
                            static = static + formula[1][key] * value
                        elseif formula[2][key] then
                            dynamic = dynamic + formula[2][key] * value
                        else
                            raise("Unknown combo " .. program .. "." .. key)
                        end
                    end
                    local color = vertex and (combos.VERTEXCOLOR == 1 or combos.VERTEXALPHATEXBLENDFACTOR == 1
                                              or combos.USESCOLOR == 1 or combos.COLORMODULATE == 1
                                              or combos.WORLDVERTEXTRANSITION == 1
                                              or family == "spritecard" or family == "spline" or family == "cable"
                                              or family == "particlesphere")
                    local key = string.format("%d:%s:%010d:%010d", vertex and 1 or 0, program:lower() .. "!", static, dynamic)
                    if byKey[key] then raise("Duplicate SM5 key " .. key) end
                    table.insert(rows, key)
                    byKey[key] = string.format('    {%s, "%s", %d, %d, {%s, sizeof(%s), %s}},',
                        tostring(vertex), program, static, dynamic, symbol, symbol, tostring(color))
                end
            end
            local function enumerate(i)
                if i > #dimensions then return variant() end
                local dim = dimensions[i]
                for v = dim[3] or 0, dim[2] or 1 do
                    combos[dim[1]] = v
                    enumerate(i + 1)
                end
            end
            enumerate(1)
        end

        -- Explicit PC allow-list. Unlisted terms are zero.
        local generic = "vertexlit_and_unlit_generic"
        local function rigid(c) return c.SKINNING == 0 end
        local function staticOnly(c) return c.DYNAMIC_LIGHT == 0 end
        local function noLights(c) return c.NUM_LIGHTS == 0 end
        emit("emissive_scroll", true, {"emissive_scroll_blended_pass_vs20", "emissive_scroll_blended_pass_vs30"},
             {{"SKINNING"}, {"COMPRESSED_VERTS", alias=rigid}})
        emit("emissive_scroll", false, {"emissive_scroll_blended_pass_ps20", "emissive_scroll_blended_pass_ps20b",
                                       "emissive_scroll_blended_pass_ps30"}, {})
        local vs = {{"VERTEXCOLOR"}, {"DOPIXELFOG"}, {"SEPARATE_DETAIL_UVS"}, {"HALFLAMBERT", alias=true},
                    {"SKINNING"}, {"COMPRESSED_VERTS", alias=rigid}, {"DECAL", alias=true}}
        emit(generic, true, {generic .. "_vs30"}, vs)
        vs[#vs] = {"USE_STATIC_CONTROL_FLOW", alias=true}
        emit(generic, true, {generic .. "_vs20"}, vs)
        local ps = {{"VERTEXCOLOR"}, {"DOPIXELFOG"}, {"WRITEWATERFOGTODESTALPHA"}, {"HEIGHT_FOG"},
                    {"BLENDTINTBYBASEALPHA"}}
        emit(generic, false, {generic .. "_ps30", generic .. "_ps20b"}, ps)
        table.insert(ps, {"SRGB_INPUT_ADAPTER", 1, 1})
        emit(generic, false, {generic .. "_ps20b"}, ps)
        -- DETAIL_BLEND_MODE != 0 requires DETAILTEXTURE. No BLENDTINTBYBASEALPHA
        -- with detail. The shared common_ps_fxc.h skips apply above.
        emit(generic, false, {generic .. "_ps30", generic .. "_ps20b"},
             {{"VERTEXCOLOR"}, {"DOPIXELFOG"}, {"DETAILTEXTURE", 1, 1}, {"DETAIL_BLEND_MODE", 9}})

        -- VertexLitGeneric uses the same non-bump pair. VERTEXCOLOR is
        -- excluded, and each lit VS has at least one source of light.
        local lit = {{"DOPIXELFOG"}, {"STATICLIGHT"}, {"DYNAMIC_LIGHT"}, {"HALFLAMBERT", alias=staticOnly},
                     {"COMPRESSED_VERTS"}, {"SKINNING"}, {"DECAL", alias=true}}
        local function validLighting(c)
            if c.STATICLIGHT == 0 and c.DYNAMIC_LIGHT == 0 then return false end
            if c.NUM_LIGHTS and c.NUM_LIGHTS > 0 and
               (c.USE_STATIC_CONTROL_FLOW == 1 or c.DYNAMIC_LIGHT == 0) then return false end
            return true
        end
        emit(generic, true, {generic .. "_vs30"}, lit, validLighting, "SOURCE_VS30")
        lit[#lit] = {"USE_STATIC_CONTROL_FLOW", alias=staticOnly}
        table.insert(lit, {"NUM_LIGHTS", 2})
        emit(generic, true, {generic .. "_vs20"}, lit, validLighting)
        emit(generic, false, {generic .. "_ps20b", generic .. "_ps30"},
             {{"DIFFUSELIGHTING", 1, 1}, {"DOPIXELFOG"}, {"WRITEWATERFOGTODESTALPHA"},
              {"HEIGHT_FOG"}, {"BLENDTINTBYBASEALPHA"}})
        emit(generic, false, {generic .. "_ps20b", generic .. "_ps30"},
             {{"DIFFUSELIGHTING", 1, 1}, {"DOPIXELFOG"}, {"WRITEWATERFOGTODESTALPHA"}, {"DETAILTEXTURE", 1, 1}, {"DETAIL_BLEND_MODE", 9}})
        emit(generic, false, {generic .. "_ps20b", generic .. "_ps30"},
             {{"SELFILLUM", 1, 1}, {"DIFFUSELIGHTING"}, {"VERTEXCOLOR"}, {"DOPIXELFOG"},
              {"WRITEWATERFOGTODESTALPHA"}},
             function (c) return c.VERTEXCOLOR == 0 or c.DIFFUSELIGHTING == 0 end)

        emit(generic, false, {generic .. "_ps20b", generic .. "_ps30"},
             {{"DIFFUSELIGHTING", 1, 1}, {"DOPIXELFOG"}, {"SELFILLUM", 1, 1},
              {"WRITEWATERFOGTODESTALPHA"}, {"DETAILTEXTURE", 1, 1}, {"DETAIL_BLEND_MODE", 9}})
        emit(generic, false, {generic .. "_ps20b", generic .. "_ps30"},
             {{"DIFFUSELIGHTING", 1, 1}, {"DOPIXELFOG"}, {"SELFILLUM", 1, 1},
              {"WRITEWATERFOGTODESTALPHA"}, {"CUBEMAP", 1, 1}, {"ENVMAPMASK"}})
        emit(generic, false, {generic .. "_ps20b", generic .. "_ps30"},
             {{"CUBEMAP", 1, 1}, {"DIFFUSELIGHTING", 1, 1}, {"DOPIXELFOG"}, {"ENVMAPMASK"},
              {"DETAILTEXTURE", 1, 1}, {"DETAIL_BLEND_MODE", 9}, {"WRITEWATERFOGTODESTALPHA"}})
        -- Reflective models include skinned animated props, e.g. the hotel helicopter.
        local prop = {{"CUBEMAP", 1, 1}, {"SKINNING"}, {"STATICLIGHT"}, {"DYNAMIC_LIGHT"}, {"DOPIXELFOG"},
                      {"COMPRESSED_VERTS"}, {"HALFLAMBERT", alias=staticOnly}}
        emit(generic, true, {generic .. "_vs30"}, prop, nil, "SOURCE_VS30")
        table.insert(prop, {"USE_STATIC_CONTROL_FLOW", 1, 1})
        emit(generic, true, {generic .. "_vs20"}, prop)
        emit(generic, false, {generic .. "_ps20b", generic .. "_ps30"},
             {{"CUBEMAP", 1, 1}, {"DIFFUSELIGHTING"}, {"DOPIXELFOG"}, {"ENVMAPMASK"},
              {"BASEALPHAENVMAPMASK"}, {"ENVMAPFRESNEL"}, {"BLENDTINTBYBASEALPHA"}, {"WRITEWATERFOGTODESTALPHA"}},
             function (c) return c.BASEALPHAENVMAPMASK + c.ENVMAPMASK <= 1 end)

        -- Bump VS passes attenuation, PS computes direction and the diffuse
        -- term. With three baked colors the PS ignores dynamic light counts.
        local bump = generic .. "_bump"
        local bvs = {{"DOPIXELFOG"}, {"SKINNING"}, {"COMPRESSED_VERTS"}, {"USE_WITH_2B", 1, 1},
                     {"HALFLAMBERT", alias=true}, {"DECAL", alias=true}}
        emit(bump, true, {bump .. "_vs30"}, bvs, nil, "SOURCE_VS30")
        bvs[#bvs] = {"USE_STATIC_CONTROL_FLOW"}
        table.insert(bvs, {"NUM_LIGHTS", 2})
        emit(bump, true, {bump .. "_vs20"}, bvs,
             function (c) return c.USE_STATIC_CONTROL_FLOW == 0 or c.NUM_LIGHTS == 0 end)
        emit(bump, false, {bump .. "_ps20b", bump .. "_ps30"},
             {{"DIFFUSELIGHTING", 1, 1}, {"DOPIXELFOG"}, {"HALFLAMBERT", alias=noLights}, {"WRITEWATERFOGTODESTALPHA"},
              {"NUM_LIGHTS", 4}, {"AMBIENT_LIGHT"}, {"LIGHTWARPTEXTURE", alias=noLights},
              {"NORMALMAPALPHAENVMAPMASK", alias=true}})
        emit(bump, false, {bump .. "_ps20b", bump .. "_ps30"},
             {{"DIFFUSELIGHTING", 1, 1}, {"DOPIXELFOG"}, {"HALFLAMBERT", alias=noLights},
              {"NUM_LIGHTS", 4}, {"AMBIENT_LIGHT"}, {"CUBEMAP", 1, 1}, {"NORMALMAPALPHAENVMAPMASK"}, {"WRITEWATERFOGTODESTALPHA"}})
        -- Lighthouse brick uses detail with regular per-pixel lights.
        emit(bump, false, {bump .. "_ps20b", bump .. "_ps30"},
             {{"DIFFUSELIGHTING", 1, 1}, {"DOPIXELFOG"}, {"HALFLAMBERT", alias=noLights},
              {"NUM_LIGHTS", 4}, {"AMBIENT_LIGHT"}, {"DETAILTEXTURE", 1, 1}, {"WRITEWATERFOGTODESTALPHA"}})
        emit(bump, false, {bump .. "_ps30"}, {{"DOPIXELFOG"}, {"WRITEWATERFOGTODESTALPHA"}})
        emit(bump, false, {bump .. "_ps30"},
             {{"DIFFUSELIGHTING", 1, 1}, {"DOPIXELFOG"}, {"HALFLAMBERT", alias=noLights},
              {"NUM_LIGHTS", 4}, {"AMBIENT_LIGHT"}, {"SELFILLUM", 1, 1}, {"CUBEMAP"},
              {"NORMALMAPALPHAENVMAPMASK"}, {"WRITEWATERFOGTODESTALPHA"}},
             function (c) return c.NORMALMAPALPHAENVMAPMASK <= c.CUBEMAP end)
        emit(bump, false, {bump .. "_ps30"},
             {{"DIFFUSELIGHTING", 1, 1}, {"DOPIXELFOG"}, {"HALFLAMBERT", alias=noLights},
              {"NUM_LIGHTS", 4}, {"AMBIENT_LIGHT"}, {"DETAILTEXTURE", 1, 1}, {"DETAIL_BLEND_MODE", 5},
              {"LIGHTWARPTEXTURE", alias=noLights}, {"CUBEMAP"}, {"NORMALMAPALPHAENVMAPMASK"},
              {"WRITEWATERFOGTODESTALPHA"}},
             function (c)
                 if c.NORMALMAPALPHAENVMAPMASK > c.CUBEMAP or c.CUBEMAP + c.LIGHTWARPTEXTURE > 1 then return false end
                 if c.DETAIL_BLEND_MODE == 0 then return c.CUBEMAP + c.LIGHTWARPTEXTURE == 1 end
                 if c.NORMALMAPALPHAENVMAPMASK == 1 then return false end
                 if c.DETAIL_BLEND_MODE == 2 then return true end
                 return c.LIGHTWARPTEXTURE == 0 and (c.DETAIL_BLEND_MODE == 5 or c.CUBEMAP == 0)
             end)
        -- Lighthouse broken wall requests detail mode 7. The retail PS30
        -- index carries into filter bit 1. Without a flashlight the VCS
        -- aliases 1797880 to 1726200 (mode 0), including both fog writes.
        emit(bump, false, {bump .. "_ps30"},
             {{"DIFFUSELIGHTING", 1, 1}, {"DOPIXELFOG"}, {"HALFLAMBERT", 0, alias=noLights},
              {"NUM_LIGHTS", 4}, {"AMBIENT_LIGHT"}, {"DETAILTEXTURE", 1, 1}, {"DETAIL_BLEND_MODE", 0},
              {"LIGHTWARPTEXTURE", 0, alias=noLights}, {"CUBEMAP", 1, 1}, {"NORMALMAPALPHAENVMAPMASK", 1, 1},
              {"WRITEWATERFOGTODESTALPHA"}, {"FLASHLIGHTDEPTHFILTERMODE", 1, 1, alias=true}})
        local staticBump = {{"STATICLIGHT3", 1, 1}, {"DOPIXELFOG"}, {"COMPRESSED_VERTS"},
                            {"USE_WITH_2B", 1, 1}, {"HALFLAMBERT", alias=true}, {"DECAL", alias=true}}
        emit(bump, true, {bump .. "_vs30"}, staticBump)
        staticBump[#staticBump] = {"USE_STATIC_CONTROL_FLOW", alias=true}
        emit(bump, true, {bump .. "_vs20"}, staticBump)
        emit(bump, false, {bump .. "_ps20b", bump .. "_ps30"},
             {{"STATICLIGHT3", 1, 1}, {"DIFFUSELIGHTING", 1, 1}, {"DOPIXELFOG"}, {"CUBEMAP"},
              {"LIGHTWARPTEXTURE"}, {"NORMALMAPALPHAENVMAPMASK", alias=function(c) return c.CUBEMAP == 0 end},
              {"HALFLAMBERT", alias=true}, {"NUM_LIGHTS", 4, alias=true}, {"AMBIENT_LIGHT", alias=true},
              {"WRITEWATERFOGTODESTALPHA"}})
        -- PC filter indices affect bytecode only with a bound shadow map.
        local filter = {"FLASHLIGHTDEPTHFILTERMODE", 2, alias=function(c) return c.FLASHLIGHTSHADOWS == 0 end}
        local flashVS = {{"FLASHLIGHT", 1, 1}, {"DOPIXELFOG"}, {"SKINNING"}, {"COMPRESSED_VERTS"},
                         {"STATICLIGHT"}, {"DYNAMIC_LIGHT"}, {"HALFLAMBERT", alias=staticOnly},
                         {"DECAL", alias=true}}
        emit(generic, true, {generic .. "_vs30"}, flashVS, nil, "SOURCE_VS30")
        flashVS[#flashVS] = {"USE_STATIC_CONTROL_FLOW", alias=staticOnly}
        emit(generic, true, {generic .. "_vs20"}, flashVS,
             function(c) return c.DYNAMIC_LIGHT == 0 or c.USE_STATIC_CONTROL_FLOW == 1 end)
        emit(generic, true, {generic .. "_vs30", generic .. "_vs20"},
             {{"VERTEXCOLOR", 1, 1}, {"FLASHLIGHT", 1, 1}, {"DOPIXELFOG"}, {"COMPRESSED_VERTS"}})
        emit(generic, false, {generic .. "_ps20b", generic .. "_ps30"},
             {{"FLASHLIGHT", 1, 1}, filter, {"FLASHLIGHTSHADOWS"}, {"DIFFUSELIGHTING", 0}, {"VERTEXCOLOR", 1, 1}, {"DOPIXELFOG"}})
        emit(generic, true, {generic .. "_vs30", generic .. "_vs20"},
             {{"TREESWAY", 2, 1}, {"FLASHLIGHT"}, {"DOPIXELFOG"}, {"COMPRESSED_VERTS"}, {"STATICLIGHT"}})
        emit(generic, true, {generic .. "_vs30"},
             {{"TREESWAY", 2, 1}, {"DYNAMIC_LIGHT", 1, 1}, {"DOPIXELFOG"}, {"COMPRESSED_VERTS"}, {"STATICLIGHT"}},
             nil, "SOURCE_VS30")
        local function validFlashDetail(c)
            if c.DETAILTEXTURE == 0 then return c.DETAIL_BLEND_MODE == 0 end
            return c.BLENDTINTBYBASEALPHA == 0
        end
        emit(generic, false, {generic .. "_ps20b", generic .. "_ps30"},
             {{"FLASHLIGHT", 1, 1}, filter, {"FLASHLIGHTSHADOWS"}, {"DIFFUSELIGHTING"}, {"DOPIXELFOG"},
              {"DETAILTEXTURE"}, {"DETAIL_BLEND_MODE", 9}, {"BLENDTINTBYBASEALPHA"}}, validFlashDetail)
        -- The PC bump VS is unchanged. The PS replaces all local lighting
        -- with the projected light. NUM_LIGHTS and AMBIENT_LIGHT must be zero.
        emit(bump, false, {bump .. "_ps20b", bump .. "_ps30"},
             {{"FLASHLIGHT", 1, 1}, filter, {"FLASHLIGHTSHADOWS"}, {"DIFFUSELIGHTING", 1, 1}, {"DOPIXELFOG"},
              {"HALFLAMBERT", alias=true}, {"LIGHTWARPTEXTURE", alias=true},
              {"NORMALMAPALPHAENVMAPMASK", alias=true}, {"STATICLIGHT3", alias=true},
              {"DETAILTEXTURE"}, {"DETAIL_BLEND_MODE", 6}, {"BLENDTINTBYBASEALPHA"}}, validFlashDetail)
        emit("world_flashlight", true, {"lightmappedgeneric_flashlight_vs20", "lightmappedgeneric_flashlight_vs30"},
             {{"DOPIXELFOG"}, {"NORMALMAP"}, {"WORLDVERTEXTRANSITION"}, {"DETAIL"}})
        emit("world_flashlight", false, {"flashlight_ps20b", "flashlight_ps30"},
             {filter, {"FLASHLIGHTSHADOWS"}, {"DOPIXELFOG"}, {"NORMALMAP", 2}, {"NORMALMAP2"}, {"WORLDVERTEXTRANSITION"},
              {"BLENDTINTBYBASEALPHA"}, {"DETAILTEXTURE"}, {"DETAIL_BLEND_MODE", 11}},
             function(c)
                 if c.NORMALMAP2 == 1 and (c.NORMALMAP == 0 or c.WORLDVERTEXTRANSITION == 0) then return false end
                 if c.DETAILTEXTURE == 0 then return c.DETAIL_BLEND_MODE == 0 end
                 if c.DETAIL_BLEND_MODE == 10 then return c.NORMALMAP ~= 0 end
                 if c.DETAIL_BLEND_MODE == 7 then return c.BLENDTINTBYBASEALPHA == 0 end
                 if c.DETAIL_BLEND_MODE == 11 then return c.NORMALMAP == 0 end
                 return c.DETAIL_BLEND_MODE == 0 or (c.NORMALMAP == 0 and c.BLENDTINTBYBASEALPHA == 0)
             end)
        local registerModels = import("native_sm5_models", {rootdir = dir})
        registerModels(emit)
        import("native_sm5_eyes", {rootdir = dir})(emit)
        import("native_sm5_misc", {rootdir = dir})(emit)
        import("native_sm5_effects", {rootdir = dir})(emit)
        import("native_sm5_water", {rootdir = dir})(emit)
        local world = "lightmappedgeneric"
        -- Triplanar foliage, subway glass and emissive signs from the stock selector sweep.
        emit(world, true, {world .. "_vs20"},
             {{"SEAMLESS", 1, 1}, {"DOPIXELFOG"}, {"FASTPATH", alias=true}})
        emit(world, true, {world .. "_vs20"},
             {{"TANGENTSPACE", 1, 1}, {"ENVMAP_MASK", 1, 1}, {"DETAILTEXTURE", 1, 1}, {"DOPIXELFOG"}, {"FASTPATH"}})
        emit(world, true, {world .. "_vs20"},
             {{"TANGENTSPACE", 1, 1}, {"ENVMAP_MASK"}, {"SELFILLUM", 1, 1, alias=true}, {"DOPIXELFOG"}, {"FASTPATH"}})
        local function surface(extra, fast)
            table.insert(extra, {"DOPIXELFOG"})
            table.insert(extra, {"WRITEWATERFOGTODESTALPHA"})
            table.insert(extra, {"FASTPATH", alias=not fast})
            table.insert(extra, {"FASTPATHENVMAPCONTRAST", alias=fast ~= "reflection"})
            emit(world, false, {world .. "_ps20b"}, extra,
                 function (c) return c.FASTPATH == 1 or c.FASTPATHENVMAPCONTRAST == 0 end)
        end
        surface({{"SEAMLESS", 1, 1}, {"DETAIL_BLEND_MODE", 12, 12}})
        surface({{"CUBEMAP", 1, 1}, {"ENVMAPMASK", 1, 1}, {"DETAIL_BLEND_MODE", 0}}, "reflection")
        surface({{"CUBEMAP", 1, 1}, {"ENVMAPMASK"}, {"SELFILLUM", 1, 1}, {"DETAIL_BLEND_MODE", 12, 12}}, "reflection")
        surface({{"BASEALPHAENVMAPMASK", 1, 1}, {"DETAIL_BLEND_MODE", 0}})
        for _, mode in ipairs({0, 7, 10}) do
            surface({{"NORMALMAPALPHAENVMAPMASK", 1, 1, alias=true}, {"BUMPMAP", 2, 1},
                     {"DIFFUSEBUMPMAP", 1, 1}, {"BASETEXTURE2"}, {"DETAIL_BLEND_MODE", mode, mode}})
        end
        surface({{"NORMALMAPALPHAENVMAPMASK", 1, 1, alias=true}, {"BUMPMAP", 2, 2}, {"DIFFUSEBUMPMAP", 1, 1},
                 {"DETAIL_BLEND_MODE", 12, 12}, {"SELFILLUM", 1, 1}}, "emissive")
        surface({{"NORMALMAPALPHAENVMAPMASK", 1, 1, alias=true}, {"BUMPMAP", 2, 2}, {"DIFFUSEBUMPMAP", 1, 1},
                 {"DETAIL_BLEND_MODE", 12, 12}, {"BLENDTINTBYBASEALPHA", 1, 1}})
        surface({{"NORMALMAPALPHAENVMAPMASK", 1, 1, alias=true}, {"BUMPMAP", 2, 1}, {"DIFFUSEBUMPMAP", 1, 1},
                 {"DETAIL_BLEND_MODE", 12, 12}, {"BASETEXTURE2", 1, 1}, {"BUMPMAP2", 1, 1}, {"FANCY_BLENDING", 1, 1}})
        emit(world, true, {world .. "_vs20"},
             {{"VERTEXCOLOR"}, {"DOPIXELFOG"}, {"VERTEXALPHATEXBLENDFACTOR"}, {"FASTPATH"},
              {"BUMPMAP"}, {"DIFFUSEBUMPMAP"}, {"FANCY_BLENDING"}, {"DETAILTEXTURE"},
              {"SELFILLUM", alias=true}},
             function (c)
                 return c.BUMPMAP == c.DIFFUSEBUMPMAP and
                        (c.SELFILLUM == 0 or (c.DETAILTEXTURE == 0 and c.VERTEXALPHATEXBLENDFACTOR == 0)) and
                        (c.FANCY_BLENDING == 0 or c.VERTEXALPHATEXBLENDFACTOR == 1)
             end)
        -- Without an environment map the PS fast-path controls have no effect.
        -- Preserve the skip !$FASTPATH && $FASTPATHENVMAPCONTRAST.
        emit(world, false, {world .. "_ps20b"},
             {{"DOPIXELFOG"}, {"DETAIL_BLEND_MODE", 12, 12}, {"BASETEXTURE2"}, {"BLENDTINTBYBASEALPHA"},
              {"WRITEWATERFOGTODESTALPHA"}, {"FASTPATH", alias=true}, {"FASTPATHENVMAPCONTRAST", alias=true},
              {"BUMPMAP", 2}, {"DIFFUSEBUMPMAP"}, {"BUMPMAP2"}, {"FANCY_BLENDING"}, {"MASKEDBLENDING"}},
             function (c)
                 if c.FASTPATH == 0 and c.FASTPATHENVMAPCONTRAST ~= 0 then return false end
                 if (c.BUMPMAP ~= 0) ~= (c.DIFFUSEBUMPMAP ~= 0) then return false end
                 if c.BUMPMAP2 ~= 0 and c.BUMPMAP == 0 then return false end
                 if c.FANCY_BLENDING ~= 0 and c.BASETEXTURE2 == 0 and c.BUMPMAP2 == 0 then return false end
                 if c.MASKEDBLENDING ~= 0 and c.FANCY_BLENDING == 0 then return false end
                 if c.BLENDTINTBYBASEALPHA ~= 0 and c.FANCY_BLENDING ~= 0 then return false end
                 return true
             end)
        -- Wet terrain can also retain the normal-alpha reflection mask
        -- when no local cubemap is available (nature/blend_urbandirtlawn01wet).
        -- Without CUBEMAP, the alpha mask is never read.
        emit(world, false, {world .. "_ps20b"},
             {{"NORMALMAPALPHAENVMAPMASK", 1, 1, alias=true}, {"BUMPMAP", 2, 1}, {"DIFFUSEBUMPMAP", 1, 1},
              {"DETAIL_BLEND_MODE", 12, 12}, {"DOPIXELFOG"}, {"BASETEXTURE2"}, {"WRITEWATERFOGTODESTALPHA"},
              {"FASTPATH", alias=true}, {"FASTPATHENVMAPCONTRAST", alias=true}},
             function (c) return c.FASTPATH == 1 or c.FASTPATHENVMAPCONTRAST == 0 end)
        -- Source leaves BASEALPHAENVMAPMASK enabled when the map cubemap
        -- is unavailable. Base alpha still must not become opacity.
        emit(world, false, {world .. "_ps20b"},
             {{"BASEALPHAENVMAPMASK", 1, 1}, {"DETAIL_BLEND_MODE", 12, 12}, {"DOPIXELFOG"},
              {"FASTPATH", alias=true}, {"FASTPATHENVMAPCONTRAST", alias=true}, {"WRITEWATERFOGTODESTALPHA"},
              {"BASETEXTURE2"}},
             function (c) return c.FASTPATH == 1 or c.FASTPATHENVMAPCONTRAST == 0 end)
        -- Reflective transitions, including the underwater refraction pass.
        emit(world, true, {world .. "_vs20"},
             {{"TANGENTSPACE", 1, 1}, {"VERTEXALPHATEXBLENDFACTOR", 1, 1}, {"FANCY_BLENDING", 1, 1},
              {"DOPIXELFOG"}, {"FASTPATH"}, {"BUMPMAP", 1, 1}, {"DIFFUSEBUMPMAP", 1, 1}})
        emit(world, false, {world .. "_ps20b"},
             {{"BASETEXTURE2", 1, 1}, {"BUMPMAP", 2, 1}, {"BUMPMAP2", 1, 1}, {"CUBEMAP", 1, 1},
              {"NORMALMAPALPHAENVMAPMASK", 1, 1}, {"DIFFUSEBUMPMAP", 1, 1}, {"FANCY_BLENDING"},
              {"DETAIL_BLEND_MODE", 12, 12}, {"DOPIXELFOG"}, {"FASTPATH"}, {"FASTPATHENVMAPCONTRAST"},
              {"WRITEWATERFOGTODESTALPHA"}},
             function (c) return c.FASTPATH == 1 or c.FASTPATHENVMAPCONTRAST == 0 end)
        -- Reflective detail uses an optional normal alpha mask on bumpmapped
        -- surfaces, or the inverse base alpha on flat material.
        emit(world, true, {world .. "_vs20"},
             {{"TANGENTSPACE", 1, 1}, {"VERTEXCOLOR"}, {"DOPIXELFOG"}, {"FASTPATH"}, {"DETAILTEXTURE", 1, 1}, {"VERTEXALPHATEXBLENDFACTOR"},
              {"BUMPMAP"}, {"DIFFUSEBUMPMAP"}},
             function (c) return c.BUMPMAP == c.DIFFUSEBUMPMAP end)
        emit(world, false, {world .. "_ps20b"},
             {{"CUBEMAP", 1, 1}, {"DOPIXELFOG"}, {"WRITEWATERFOGTODESTALPHA"}, {"DETAIL_BLEND_MODE", 10}, {"FASTPATH"},
              {"FASTPATHENVMAPCONTRAST"}, {"BUMPMAP", 2}, {"DIFFUSEBUMPMAP"},
              {"NORMALMAPALPHAENVMAPMASK"}, {"BASEALPHAENVMAPMASK"}, {"BASETEXTURE2"}},
             function (c)
                 if c.BASETEXTURE2 ~= 0 and c.DETAIL_BLEND_MODE ~= 0 then return false end
                 if c.FASTPATH == 0 and c.FASTPATHENVMAPCONTRAST ~= 0 then return false end
                 if (c.BUMPMAP ~= 0) ~= (c.DIFFUSEBUMPMAP ~= 0) then return false end
                 if c.BUMPMAP == 0 then return c.NORMALMAPALPHAENVMAPMASK == 0 and c.DETAIL_BLEND_MODE == 0 end
                 return c.BASEALPHAENVMAPMASK == 0 and
                        (c.DETAIL_BLEND_MODE == 0 or c.DETAIL_BLEND_MODE == 7 or c.DETAIL_BLEND_MODE == 10)
             end)
        -- Reflective world surfaces without detail or a second normal map.
        emit(world, true, {world .. "_vs20"},
             {{"TANGENTSPACE", 1, 1}, {"VERTEXCOLOR"}, {"VERTEXALPHATEXBLENDFACTOR"}, {"DOPIXELFOG"}, {"FASTPATH"}, {"ENVMAP_MASK"},
              {"BUMPMAP"}, {"DIFFUSEBUMPMAP"}},
             function (c) return c.BUMPMAP == c.DIFFUSEBUMPMAP and c.ENVMAP_MASK + c.BUMPMAP <= 1 end)
        emit(world, false, {world .. "_ps20b"},
             {{"CUBEMAP", 1, 1}, {"BASETEXTURE2"}, {"DOPIXELFOG"}, {"WRITEWATERFOGTODESTALPHA"}, {"DETAIL_BLEND_MODE", 12, 12}, {"FASTPATH"},
              {"FASTPATHENVMAPCONTRAST"}, {"BUMPMAP", 2}, {"DIFFUSEBUMPMAP"}, {"BASEALPHAENVMAPMASK"},
              {"ENVMAPMASK"}, {"NORMALMAPALPHAENVMAPMASK"}, {"BLENDTINTBYBASEALPHA"}},
             function (c)
                 if c.FASTPATH == 0 and c.FASTPATHENVMAPCONTRAST ~= 0 then return false end
                 if (c.BUMPMAP ~= 0) ~= (c.DIFFUSEBUMPMAP ~= 0) then return false end
                 if c.BUMPMAP == 0 then
                     return c.NORMALMAPALPHAENVMAPMASK == 0 and c.BASEALPHAENVMAPMASK + c.ENVMAPMASK <= 1
                 end
                 return c.BASEALPHAENVMAPMASK == 0 and c.ENVMAPMASK == 0
             end)
        -- Illuminated windows combine cubemap reflections with an emissive mask.
        emit(world, true, {world .. "_vs20"},
             {{"TANGENTSPACE", 1, 1}, {"SELFILLUM", 1, 1, alias=true}, {"DOPIXELFOG"}, {"FASTPATH"},
              {"BUMPMAP", 1, 1}, {"DIFFUSEBUMPMAP", 1, 1}})
        emit(world, false, {world .. "_ps20b"},
             {{"CUBEMAP", 1, 1}, {"SELFILLUM", 1, 1}, {"DOPIXELFOG"}, {"DETAIL_BLEND_MODE", 12, 12},
              {"FASTPATH"}, {"FASTPATHENVMAPCONTRAST"}, {"BUMPMAP", 2, 1}, {"DIFFUSEBUMPMAP", 1, 1},
              {"NORMALMAPALPHAENVMAPMASK"}, {"WRITEWATERFOGTODESTALPHA"}},
             function (c) return c.FASTPATH == 1 or c.FASTPATHENVMAPCONTRAST == 0 end)
        -- The fast path selects a white self-illumination tint, otherwise c7.
        emit(world, false, {world .. "_ps20b"},
             {{"SELFILLUM", 1, 1}, {"DOPIXELFOG"}, {"DETAIL_BLEND_MODE", 12, 12}, {"FASTPATH"},
              {"FASTPATHENVMAPCONTRAST", alias=true}, {"BUMPMAP", 2}, {"DIFFUSEBUMPMAP"},
              {"WRITEWATERFOGTODESTALPHA"}},
             function (c)
                 return (c.FASTPATH == 1 or c.FASTPATHENVMAPCONTRAST == 0) and
                        (c.BUMPMAP ~= 0) == (c.DIFFUSEBUMPMAP ~= 0)
             end)
        -- PC detail with plain, directional or SSBump lightmaps.
        -- Refraction uses the same shading with underwater fog in alpha.
        emit(world, false, {world .. "_ps20b"},
             {{"DOPIXELFOG"}, {"DETAIL_BLEND_MODE", 11}, {"BASETEXTURE2"}, {"FASTPATH", alias=true}, {"WRITEWATERFOGTODESTALPHA"},
              {"FASTPATHENVMAPCONTRAST", alias=true}, {"BUMPMAP", 2}, {"DIFFUSEBUMPMAP"}, {"BUMPMAP2"},
              {"FANCY_BLENDING"}},
             function (c)
                 if c.FASTPATH == 0 and c.FASTPATHENVMAPCONTRAST ~= 0 then return false end
                 if (c.BUMPMAP ~= 0) ~= (c.DIFFUSEBUMPMAP ~= 0) then return false end
                 if c.BUMPMAP2 ~= 0 and c.BUMPMAP == 0 then return false end
                 if c.FANCY_BLENDING ~= 0 and (c.BASETEXTURE2 == 0 or (c.BUMPMAP ~= 0 and c.DETAIL_BLEND_MODE ~= 0)) then return false end
                 local mode = c.DETAIL_BLEND_MODE
                 if mode == 6 or mode == 9 then return false end
                 if mode == 7 and (c.FANCY_BLENDING ~= 0 or c.BUMPMAP2 ~= 0) then return false end
                 if mode == 10 then return c.BUMPMAP ~= 0 end
                 if mode == 11 then return c.BUMPMAP == 0 end
                 return true
             end)
        -- Common fog VS programs require DOPIXELFOG xor HARDWAREFOGBLEND.
        -- COMPRESSED_VERTS only controls unused normals in these rigid passes.
        emit("unlittwotexture", true, {"unlittwotexture_vs20"},
             {{"DOPIXELFOG", 1, 1}, {"COMPRESSED_VERTS", alias=true}})
        emit("unlittwotexture", false, {"unlittwotexture_ps20b"}, {{"TRANSLUCENT"}})
        emit("unlittwotexture", true, {"unlittwotexture_vs20"},
             {{"DOPIXELFOG", 1, 1}, {"SKINNING", 1, 1}, {"COMPRESSED_VERTS"}})
        emit("decalmodulate", true, {"decalmodulate_vs30"},
             {{"VERTEXCOLOR"}, {"DOPIXELFOG", 1, 1}, {"SKINNING", 1, 1}, {"COMPRESSED_VERTS"}})
        emit("decalmodulate", true, {"decalmodulate_vs20", "decalmodulate_vs30"},
             {{"VERTEXCOLOR"}, {"DOPIXELFOG", 1, 1}, {"COMPRESSED_VERTS", alias=true}})
        emit("decalmodulate", false, {"decalmodulate_ps20b", "decalmodulate_ps30"}, {{"VERTEXALPHA"}})
        emit("depthwrite", true, {"depthwrite_vs20", "depthwrite_vs30"}, {{"COMPRESSED_VERTS", alias=true}})
        emit("depthwrite", true, {"depthwrite_vs20", "depthwrite_vs30"},
             {{"SKINNING", 1, 1}, {"COMPRESSED_VERTS"}})
        emit("depthwrite", true, {"depthwrite_vs20", "depthwrite_vs30"},
             {{"TREESWAY", 2, 1}, {"SKINNING"}, {"COMPRESSED_VERTS", alias=rigid}})
        emit("depthwrite", true, {"writez_vs20"},
             {{"DOPIXELFOG", 1, 1}, {"COMPRESSED_VERTS", alias=true}}, nil, "WRITEZ")
        emit("depthwrite", false, {"depthwrite_ps20b", "depthwrite_ps30"}, {{"ALPHACLIP", 2}})
        emit("depthwrite", false, {"white_ps20"}, {}, nil, "WHITE")

        emit("screen", true, {"screenspaceeffect_vs20"}, {{"VERTEXCOLOR"}, {"TRANSFORMVERTS"}})
        emit("screen", true, {"downsample_vs20"}, {}, nil, "DOWNSAMPLE")
        emit("screen", false, {"downsample_ps20b"}, {}, nil, "DOWNSAMPLE")
        emit("screen", false, {"bloom_ps20b"}, {}, nil, "BLOOM")
        emit("screen", false, {"copy_fp_rt_ps20b"}, {}, nil, "COPY_FP_RT")
        -- All four PC FXC entry points return the unmodified framebuffer.
        emit("screen", false, {"floattoscreen_ps20b", "floattoscreen_vanilla_ps20b",
                               "floattoscreen_notonemap_ps20b", "floatcombine_ps20b"}, {}, nil, "FLOAT_TO_SCREEN")
        emit("screen", false, {"floatcombine_autoexpose_ps20b"}, {}, nil, "AUTOEXPOSE")
        emit("sky", true, {"sky_vs20"}, {})
        emit("sky", false, {"sky_ps20b"}, {})
        emit("sky", false, {"sky_hdr_compressed_rgbs_ps20b"}, {}, nil, "RGBS")
        emit("shadow", true, {"shadow_vs20"}, {{"DOPIXELFOG", 1, 1}})
        emit("shadow", false, {"shadow_ps20b"}, {{"BLOBBY_SHADOWS"}})
        emit("sprite", true, {"sprite_vs20"}, {{"VERTEXCOLOR"}, {"SRGB"}, {"DOPIXELFOG", 1, 1}})
        emit("sprite", false, {"sprite_ps20b"},
             {{"VERTEXCOLOR"}, {"SRGB"}, {"CONSTANTCOLOR"}, {"HDRTYPE", 2}, {"HDRENABLED"}})
        emit("spline", true, {"splinerope_vs20"}, {}, nil, "ROPE")
        emit("spline", false, {"splinerope_ps20b"}, {{"SHADOWDEPTH"}}, nil, "ROPE")
        emit("spline", true, {"splinecard_vs20"},
             {{"ORIENTATION", 3}, {"VERTEXFOG"}, {"ANIMBLEND_OR_MAXLUMFRAMEBLEND1", alias=true}})
        -- SpriteCard uses one unpacked interpolator layout per sequence count.
        -- The original PC shader never executes the X360 instancing path.
        emit("spritecard", true, {"spritecard_vs20"},
             {{"ORIENTATION", 3}, {"CROP"}, {"SPRITECARDVERTEXFOG"}, {"PERPARTICLEOUTLINE"},
              {"HARDWAREFOGBLEND", alias=function(c) return c.SPRITECARDVERTEXFOG == 0 end},
              {"DUALSEQUENCE"}, {"ZOOM_ANIMATE_SEQ2", alias=function(c) return c.DUALSEQUENCE == 0 end},
              {"ADDBASETEXTURE2"}, {"EXTRACTGREENALPHA"}, {"USE_INSTANCING", alias=true},
              {"PACKED_INTERPOLATOR", alias=true}, {"ANIMBLEND_OR_MAXLUMFRAMEBLEND1", alias=true}},
             function(c)
                 -- These inputs all occupy TEXCOORD5. Match spritecard_vsxx.fxc SKIP.
                 return c.PERPARTICLEOUTLINE + c.DUALSEQUENCE + (c.ORIENTATION == 3 and 1 or 0) <= 1
             end)
        -- Preserve input signatures, texture declarations and sample counts.
        -- Remaining arithmetic switches are read from the original PS index at b6.
        emit("spritecard", false, {"spritecard_ps20", "spritecard_ps20b"},
             {{"DUALSEQUENCE"}, {"SEQUENCE_BLEND_MODE", 2, alias=true},
              {"ADDBASETEXTURE2"}, {"MAXLUMFRAMEBLEND1", alias=true}, {"MAXLUMFRAMEBLEND2", alias=true},
              {"EXTRACTGREENALPHA"}, {"COLORRAMP"}, {"ANIMBLEND", alias=true}, {"ADDSELF", alias=true},
              {"MOD2X", alias=true}, {"COLOR_LERP_PS", alias=true}, {"PACKED_INTERPOLATOR", alias=true},
              {"DISTANCEALPHA"}, {"SOFTEDGES", alias=true}, {"OUTLINE"}},
             function(c)
                 if c.DISTANCEALPHA == 0 and (c.SOFTEDGES + c.OUTLINE > 0) then return false end
                 if c.DISTANCEALPHA == 1 and c.DUALSEQUENCE + c.MAXLUMFRAMEBLEND1 + c.MAXLUMFRAMEBLEND2 > 0 then return false end
                 if c.DUALSEQUENCE == 0 and c.SEQUENCE_BLEND_MODE ~= 0 then return false end
                 return c.PACKED_INTERPOLATOR == 0 or
                        c.ANIMBLEND + c.MAXLUMFRAMEBLEND1 + c.EXTRACTGREENALPHA + c.DUALSEQUENCE == 0
             end)
        emit("screen", true, {"motion_blur_vs20"}, {})
        emit("motion_blur", false, {"motion_blur_ps20b"}, {{"D_NUM_BLUR_SAMPLES", 14}})
        emit("downsample_nohdr", false, {"downsample_nohdr_ps20b"},
             {{"BLOOMTYPE"}, {"SRGB_ADAPTER"}, {"FLOAT_BACK_BUFFER"}})
        -- PC engine_post_ps2x.fxc. Color-space and tool flags use b6.
        emit("engine_post", false, {"engine_post_ps20b"},
             {{"TOOL_MODE", alias=true}, {"LINEAR_INPUT", alias=true}, {"LINEAR_OUTPUT", alias=true},
              {"CONVERT_FROM_LINEAR"}, {"COL_CORRECT_NUM_LOOKUPS", 3}, {"NOISE_ENABLE"}, {"VIGNETTE_ENABLE"},
              {"LOCAL_CONTRAST_ENABLE"}, {"BLURRED_VIGNETTE_ENABLE"}, {"VOMIT_ENABLE"},
              {"CONVERT_TO_LINEAR", alias=true}, {"TV_GAMMA", alias=true}, {"DESATURATEENABLE", alias=true}},
             function (c)
                 return (c.LOCAL_CONTRAST_ENABLE == 1 or c.BLURRED_VIGNETTE_ENABLE == 0)
                    and (c.CONVERT_FROM_LINEAR == 0 or c.LINEAR_INPUT == 0)
                    and (c.CONVERT_TO_LINEAR == 0 or (c.CONVERT_FROM_LINEAR == 1 and c.LINEAR_OUTPUT == 0))
                    and (c.TOOL_MODE == 1 or (c.TV_GAMMA + c.DESATURATEENABLE + c.CONVERT_TO_LINEAR == 0))
             end)
        emit("blurfilter", true, {"blurfilter_vs20"}, {{"KERNEL"}})
        emit("blurfilter", false, {"blurfilter_ps20b"}, {{"KERNEL", 4}, {"CLEAR_COLOR"}, {"APPROX_SRGB_ADAPTER"}},
             function (c) return c.APPROX_SRGB_ADAPTER == 0 or (c.KERNEL > 0 and c.CLEAR_COLOR == 0) end)
        emit("unlitgeneric", true, {"unlitgeneric_vs20", "unlitgeneric_vs30"},
             {{"DOPIXELFOG", 1, 1}, {"VERTEXCOLOR"}, {"SKINNING"}, {"COMPRESSED_VERTS", alias=rigid}})
        emit("unlitgeneric", false, {"unlitgeneric_ps20b", "unlitgeneric_ps30"}, {})
        emit("unlitgeneric", false, {"unlitgeneric_notexture_ps20b"}, {}, nil, "NO_TEXTURE")
        emit("unlitgeneric", false, {"shadowbuildtexture_ps20b", "shadowbuildtexture_ps30"}, {}, nil, "BUILD_SHADOW")
        emit("unlitgeneric", false, {"modulate_ps20b", "modulate_ps30"}, {}, nil, "MODULATE")
        emit("clear_stencil", true, {"bufferclearobeystencil_vs20"}, {{"USESCOLOR"}})
        emit("clear_stencil", false, {"bufferclearobeystencil_ps20b"}, {})
        import("native_sm5_catalog", {rootdir = dir})(function (family, program, kind, fields, catalog)
            emit(family, kind:sub(1,9) == "SOURCE_VS", {program}, fields, nil, kind, catalog)
        end)
        -- Complete validation of the manifest before launching any FXC process.
        if #jobs > 0 then
            runjobs(target:fullname() .. "_sm5", function (i) jobs[i]() end,
                    {total = #jobs, comax = option.get("jobs") or os.default_njob()})
        end
        table.sort(rows)
        for i, key in ipairs(rows) do rows[i] = byKey[key] end
        local content = table.concat(includes, "\n") .. "\nstatic const Variant kVariants[] = {\n" ..
                        table.concat(rows, "\n") .. "\n};\n"
        if not os.isfile(output) or io.readfile(output) ~= content then io.writefile(output, content) end
        -- The include list and table are retained as a build-only audit
        -- manifest. No generated shader appears in C++ compiler inputs.
        depend.on_changed(function ()
            local python = os.getenv("L4D2_BUILD_PYTHON") or find_tool("python", {norun = true})
            if not python then raise("SM5 packaging requires Python 3 with bz2 on PATH.") end
            os.vrunv(type(python) == "string" and python or python.program, {"-B", packer, output, archive})
        end, {files = inputs, dependfile = target:dependfile(archive),
              changed = true})
        local digests = {}
        for file in pairs(sources) do digests[file] = hash.sha256(file) end
        json.savefile(stamp, {files = digests, archive = hash.sha256(archive)})
    end)
rule_end()
