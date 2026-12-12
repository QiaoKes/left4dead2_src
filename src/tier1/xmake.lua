target("tier1")
    set_kind("static")
    add_defines("_LIB", "LIBNAME=tier1", "TIER1_STATIC_LIB")
    add_deps("tier0")
    add_syslinks("rpcrt4", {public = true})
    add_files("../common/debug_lib_check.cpp",
              "bitbuf.cpp", "newbitbuf.cpp", "byteswap.cpp", "characterset.cpp",
              "checksum_crc.cpp", "checksum_md5.cpp", "circularbuffer.cpp",
              "commandbuffer.cpp", "convar.cpp", "datamanager.cpp", "diff.cpp",
              "exprevaluator.cpp", "generichash.cpp", "interface.cpp",
              "keyvalues.cpp", "lzmadecoder.cpp", "lzss.cpp", "memoverride_dummy.cpp",
              "mempool.cpp", "memstack.cpp", "miniprofiler_hash.cpp", "netadr.cpp",
              "processor_detect.cpp", "rangecheckedvar.cpp", "splitstring.cpp",
              "stringpool.cpp", "strtools.cpp", "tier1.cpp", "tier1_logging.cpp",
              "timeutils.cpp", "uniqueid.cpp", "utlbuffer.cpp", "utlbufferutil.cpp",
              "utlsoacontainer.cpp", "utlstring.cpp", "utlsymbol.cpp")
