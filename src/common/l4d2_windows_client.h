#pragma once

// Forced include for the client-side modules (vgui, gameui, client, ...).
//
// windows.h is pulled in first so that a later include cannot redefine the Win32
// aliases below, which collide with vgui/engine/game method names of the same name.
// vgui only uses its own SendMessage/PostMessage (IVGui and Panel), so undefining the
// Win32 spellings is safe; a file that needs the Win32 entry point must call the
// explicit SendMessageA/PostMessageA form.

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <windows.h>

#undef CreateEvent
#undef GetClassName
#undef GetProp
#undef MessageBox
#undef PostMessage
#undef RegisterClass
#undef SendMessage
