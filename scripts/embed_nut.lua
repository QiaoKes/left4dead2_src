-- Generate the byte array consumed by Source's embedded Squirrel scripts.
-- Input is relative to the target's xmake.lua. Output is in its autogen directory.
function main(target, input, output, symbol)
    import("core.project.depend")
    local source = path.join(target:scriptdir(), input)
    local header = path.join(target:autogendir(), output)
    depend.on_changed(function ()
        local script = io.readfile(source, {encoding = "binary"})
        local bytes = {"static unsigned char " .. symbol .. "[] = {"}
        for i = 1, #script do
            bytes[#bytes + 1] = string.format("0x%02x,", script:byte(i))
            if i % 16 == 0 then bytes[#bytes + 1] = "\n" end
        end
        bytes[#bytes + 1] = "0x00};\n"
        io.writefile(header, table.concat(bytes))
    end, {files = {source, path.join(os.projectdir(), "scripts/embed_nut.lua")},
          values = {symbol}, dependfile = target:dependfile(header),
          changed = not os.isfile(header)})
end
