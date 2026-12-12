-- The game client uses the original job and message types from gcsdk_game.vpc.
target("gcsdk")
    set_kind("static")
    add_defines("_LIB", "LIBNAME=gcsdk", "VERSION_SAFE_STEAM_API_INTERFACES")
    add_deps("tier0", "tier1", "vstdlib")
    add_includedirs("steamextra", "..", "../public/gcsdk", ".")
    add_files("gcbase.cpp", "gcclient.cpp", "gcconstants.cpp", "gchost.cpp", "gclogger.cpp",
              "gcmsg.cpp", "gcsession.cpp", "gcsqlquery.cpp", "job.cpp", "jobmgr.cpp", "jobtime.cpp",
              "steamextra/tier1/tsmempool.cpp", "steamextra/tier1/tsmultimempool.cpp",
              "messagelist.cpp", "netpacket.cpp", "netpacketpool.cpp", "schemasharedobject.cpp",
              "sharedobject.cpp", "sharedobjectcache.cpp", "stdafx.cpp", "string_misc.cpp",
              "steamextra/misc.cpp", "sqlaccess/columnset.cpp", "sqlaccess/record.cpp",
              "sqlaccess/recordinfo.cpp", "sqlaccess/schema.cpp", "sqlaccess/schemafull.cpp",
              "sqlaccess/schemaupdate.cpp", "sqlaccess/sqlaccess.cpp", "sqlaccess/sqlrecord.cpp",
              "sqlaccess/sqlutil.cpp")
target_end()
