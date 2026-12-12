target("gameui")
    set_kind("shared")
    add_deps("win64_redist", {inherit = false})
    add_defines("BINK_VIDEO", "DLLNAME=gameui", "GAMEUI_EXPORTS", "MEMOVERRIDE_MODULE=gameui",
                "VERSION_SAFE_STEAM_API_INTERFACES", "_USRDLL")
    add_deps("tier0", "tier1", "tier2", "tier3", "mathlib", "vstdlib", "bitmap", "dmxloader",
             "matsys_controls", "vgui_controls", "videocfg", "vpklib", "vtf")
    add_syslinks("shell32", "user32", "advapi32", "gdi32", "comdlg32", "ole32", "ws2_32", "odbc32",
                 "odbccp32", "shlwapi", "rpcrt4")
    add_includedirs(".")
    add_linkdirs("../lib/win64/lib")
    add_links("steam_api64")
    add_packages("libjpeg-turbo")
    add_files("loadingtippanel.cpp", "backgroundmenubutton.cpp", "gameconsole.cpp",
              "gameui_interface.cpp", "logofile.cpp", "modinfo.cpp", "mousemessageforwardingpanel.cpp",
              "panellistpanel.cpp", "rungameengine.cpp", "scriptobject.cpp", "sys_utils.cpp",
              "textentrybox.cpp", "tgaimagepanel.cpp", "../public/vgui_controls/vgui_controls.cpp",
              "vguisystemmoduleloader.cpp", "../common/language.cpp", "gameui_util.cpp",
              "bitmapimagepanel.cpp", "commandcheckbutton.cpp", "cvarnegatecheckbutton.cpp",
              "cvarradiobutton.cpp", "cvarslider.cpp", "cvartextentry.cpp", "keytogglecheckbutton.cpp",
              "labeledcommandcombobox.cpp", "urlbutton.cpp", "vcontrolslistpanel.cpp",
              "contentcontroldialog.cpp", "customtabexplanationdialog.cpp", "gameconsoledialog.cpp",
              "multiplayeradvanceddialog.cpp", "nonsteamserverhistory.cpp", "playerlistdialog.cpp",
              "loadcommentarydialog.cpp", "loadingdialog.cpp", "basesavegamedialog.cpp",
              "createmultiplayergamebotpage.cpp", "createmultiplayergamedialog.cpp",
              "createmultiplayergamegameplaypage.cpp", "createmultiplayergameserverpage.cpp",
              "optionsdialog.cpp", "optionssubaudio.cpp", "optionssubdifficulty.cpp",
              "optionssubgame.cpp", "optionssubkeyboard.cpp", "optionssubmouse.cpp",
              "optionssubmultiplayer.cpp", "optionssubportal.cpp", "optionssubvideo.cpp",
              "optionssubvoice.cpp", "l4d360ui/gamemodes.cpp", "l4d360ui/l4dbasepanel.cpp",
              "l4d360ui/l4dframe.cpp", "l4d360ui/uigamedata.cpp", "l4d360ui/uigamedata_invite.cpp",
              "l4d360ui/uigamedata_storage.cpp", "l4d360ui/uiavatarimage.cpp",
              "l4d360ui/vachievements.cpp", "l4d360ui/vaddonassociation.cpp", "l4d360ui/vaddons.cpp")
    add_files("l4d360ui/vattractscreen.cpp", "l4d360ui/vaudio.cpp", "l4d360ui/vaudiovideo.cpp",
              "l4d360ui/vblogpost.cpp", "l4d360ui/vcloud.cpp", "l4d360ui/vcontrolleroptions.cpp",
              "l4d360ui/vcontrolleroptionsbuttons.cpp", "l4d360ui/vcontrolleroptionssticks.cpp",
              "l4d360ui/vcustomcampaigns.cpp", "l4d360ui/vdownloadcampaign.cpp",
              "l4d360ui/vdownloads.cpp", "l4d360ui/vdropdownmenu.cpp", "l4d360ui/vflyoutmenu.cpp",
              "l4d360ui/vfooterpanel.cpp", "l4d360ui/vfoundgames.cpp", "l4d360ui/vfoundgroupgames.cpp",
              "l4d360ui/vfoundpublicgames.cpp", "l4d360ui/vgamelobby.cpp", "l4d360ui/vgamelobbychat.cpp",
              "l4d360ui/vgameoptions.cpp", "l4d360ui/vgamesettings.cpp",
              "l4d360ui/vgenericconfirmation.cpp", "l4d360ui/vgenericpanellist.cpp",
              "l4d360ui/vgenericwaitscreen.cpp", "l4d360ui/vgetlegacydata.cpp",
              "l4d360ui/vhybridbutton.cpp", "l4d360ui/vingamechapterselect.cpp",
              "l4d360ui/vingamedifficultyselect.cpp", "l4d360ui/vingamemainmenu.cpp",
              "l4d360ui/vingamekickplayerlist.cpp", "l4d360ui/vkeyboardmouse.cpp",
              "l4d360ui/vvoteoptions.cpp", "l4d360ui/vleaderboard.cpp", "l4d360ui/vloadingprogress.cpp",
              "l4d360ui/vmainmenu.cpp", "l4d360ui/vmenubackground.cpp", "l4d360ui/vmultiplayer.cpp",
              "l4d360ui/voptions.cpp", "l4d360ui/vpasswordentry.cpp", "l4d360ui/vquickjoin.cpp",
              "l4d360ui/vquickjoingroups.cpp", "l4d360ui/vscriptedmodes.cpp",
              "l4d360ui/vsignindialog.cpp", "l4d360ui/vslidercontrol.cpp",
              "l4d360ui/vspinnercontrol.cpp", "l4d360ui/vtransitionscreen.cpp", "l4d360ui/vvideo.cpp",
              "l4d360ui/vsteamcloudconfirmation.cpp")
target_end()
