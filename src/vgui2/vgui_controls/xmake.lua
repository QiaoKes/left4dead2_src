target("vgui_controls")
    set_kind("static")
    add_defines("LIBNAME=vgui_controls", "_LIB")
    add_includedirs("../../thirdparty")
    add_cxxflags("/FIl4d2_windows_client.h", {force = true})
    add_files("analogbar.cpp", "animatingimagepanel.cpp", "animationcontroller.cpp",
              "bitmapimagepanel.cpp", "buildfactoryhelper.cpp", "buildgroup.cpp", "buildmodedialog.cpp",
              "button.cpp", "checkbutton.cpp", "checkbuttonlist.cpp", "circularprogressbar.cpp",
              "combobox.cpp", "consoledialog.cpp", "controllermap.cpp", "controls.cpp",
              "cvartogglecheckbutton.cpp", "directoryselectdialog.cpp", "divider.cpp",
              "editablepanel.cpp", "expandbutton.cpp", "fileopendialog.cpp", "fileopenstatemachine.cpp",
              "../../public/filesystem_helpers.cpp", "focusnavgroup.cpp", "frame.cpp", "graphpanel.cpp",
              "image.cpp", "imagelist.cpp", "imagepanel.cpp", "inputdialog.cpp",
              "keybindinghelpdialog.cpp", "keyboardeditordialog.cpp", "label.cpp", "listpanel.cpp",
              "listviewpanel.cpp", "menu.cpp", "menubar.cpp", "menubutton.cpp", "menuitem.cpp",
              "messagebox.cpp", "messagedialog.cpp", "panel.cpp", "panellistpanel.cpp",
              "perforcefileexplorer.cpp", "perforcefilelist.cpp", "perforcefilelistframe.cpp",
              "progressbar.cpp", "progressbox.cpp", "propertydialog.cpp", "propertypage.cpp",
              "propertysheet.cpp", "querybox.cpp", "radiobutton.cpp", "richtext.cpp",
              "rotatingprogressbar.cpp", "savedocumentquery.cpp", "scalableimagepanel.cpp",
              "scrollableeditablepanel.cpp", "scrollbar.cpp", "scrollbarslider.cpp")
    add_files("sectionedlistpanel.cpp", "slider.cpp", "splitter.cpp", "subrectimage.cpp",
              "textentry.cpp", "textimage.cpp", "tgaimagepanel.cpp", "togglebutton.cpp", "tooltip.cpp",
              "toolwindow.cpp", "treeview.cpp", "treeviewlistcontrol.cpp", "urllabel.cpp",
              "wizardpanel.cpp", "wizardsubpanel.cpp", "../src/vgui_key_translation.cpp",
              "../../common/debug_lib_check.cpp")
target_end()
