target("vaudio_speex")
    set_kind("shared")
    add_defines("_USRDLL", "SPEEX_EXPORTS", "DLLNAME=vaudio_speex")
    add_deps("tier0", "tier1")
    add_includedirs("../frame_encoder", "../..", "../../audio/public", "source/libspeex")
    add_files("../frame_encoder/voice_codec_frame.cpp", "voiceencoder_speex.cpp")
    -- Build the bundled codec with the original packet format. The VPC .lib is x86.
    for _, source in ipairs({
        "nb_celp", "sb_celp", "lpc", "ltp", "lsp", "quant_lsp", "lsp_tables_nb",
        "gain_table", "gain_table_lbr", "cb_search", "filters", "bits", "modes", "vq",
        "high_lsp_tables", "vbr", "hexc_table", "exc_5_256_table", "exc_5_64_table",
        "exc_8_128_table", "exc_10_32_table", "exc_10_16_table", "exc_20_32_table",
        "hexc_10_32_table", "misc", "speex_header", "speex_callbacks", "math_approx", "stereo"
    }) do
        add_files("source/libspeex/" .. source .. ".c")
    end
target_end()
