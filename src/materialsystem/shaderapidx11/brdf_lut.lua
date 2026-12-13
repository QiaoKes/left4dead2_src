-- Integrate the two Fresnel coefficients of the GGX split sum offline.
-- The generated header is embedded in the shader DLL, never written by the game.
function main(output)
    local size, samples = 64, 256
    local rows = {"static constexpr unsigned short BrdfLut[64][64][2] = {"}
    local function half(value)
        if value <= 0 then return 0 end
        if value < 2^-14 then return math.floor(value * 2^24 + 0.5) end
        local exponent = math.floor(math.log(value) / math.log(2))
        return (exponent + 14) * 1024 + math.floor(value * 2^(10-exponent) + 0.5)
    end
    local sequence = {}
    for i = 0, samples - 1 do
        local n, radical, bit = i, 0, 0.5
        while n > 0 do
            radical = radical + (n % 2) * bit
            n, bit = math.floor(n / 2), bit / 2
        end
        sequence[i+1] = {math.cos(2 * math.pi * i / samples), radical}
    end
    for y = 0, size - 1 do
        local alpha = ((y + 0.5) / size)^2
        local k = alpha * 0.5
        local row = {}
        for x = 0, size - 1 do
            local nv = (x + 0.5) / size
            local vx = math.sqrt(1 - nv * nv)
            local a, b = 0, 0
            for _, point in ipairs(sequence) do
                local u = point[2]
                local nh = math.sqrt((1 - u) / (1 + (alpha * alpha - 1) * u))
                local vh = math.max(0, vx * point[1] * math.sqrt(math.max(0, 1 - nh * nh)) + nv * nh)
                local nl = 2 * vh * nh - nv
                if nl > 0 then
                    local visibility = nl * vh / (nh * (nv * (1 - k) + k) * (nl * (1 - k) + k))
                    local f = (1 - vh)^5
                    a, b = a + (1 - f) * visibility, b + f * visibility
                end
            end
            table.insert(row, string.format("{%d,%d}", half(a/samples), half(b/samples)))
        end
        table.insert(rows, "{" .. table.concat(row, ",") .. "},")
    end
    table.insert(rows, "};")
    io.writefile(output, table.concat(rows, "\n"))
end
