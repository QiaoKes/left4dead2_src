add_requires("gtest v1.17.0", {
    system = false,
    debug = is_mode("debug"),
    configs = {main = true, gmock = false, cmake = false, runtimes = is_mode("debug") and "MDd" or "MD"}
})

target("tier0_tests")
    set_kind("binary")
    add_deps("tier0")
    add_packages("gtest")
    -- main lives in gtest_main.lib, not in a directly linked object.
    add_ldflags("/SUBSYSTEM:CONSOLE", {force = true})
    add_files("tier0_tests.cpp")
    add_tests("default")
