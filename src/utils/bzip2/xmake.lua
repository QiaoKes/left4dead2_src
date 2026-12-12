target("bzip2")
    set_kind("static")
    add_includedirs(".", {public = true})
    add_files("blocksort.c", "bzlib.c", "compress.c", "crctable.c",
              "decompress.c", "huffman.c", "randtable.c")
