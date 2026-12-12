target("matsys_controls")
    set_kind("static")
    add_defines("LIBNAME=matsys_controls", "_LIB")
    add_deps("tier0", "tier1", "tier2", "mathlib", "bitmap")
    add_files("assetpicker.cpp", "baseassetpicker.cpp", "colorpickerpanel.cpp", "curveeditorpanel.cpp",
              "gamefiletreeview.cpp", "manipulator.cpp", "matsyscontrols.cpp", "mdlpanel.cpp",
              "mdlpicker.cpp", "mdlsequencepicker.cpp", "particlepicker.cpp", "picker.cpp",
              "potterywheelpanel.cpp", "proceduraltexturepanel.cpp", "qcgenerator.cpp",
              "sequencepicker.cpp", "sheetsequencepanel.cpp", "tgapicker.cpp", "tgapreviewpanel.cpp",
              "vmtpicker.cpp", "vmtpreviewpanel.cpp", "vtfpicker.cpp", "vtfpreviewpanel.cpp",
              "vmtpanel.cpp", "../../common/debug_lib_check.cpp")
target_end()
