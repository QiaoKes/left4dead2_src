#ifndef VGUI_VPANELHANDLE_H
#define VGUI_VPANELHANDLE_H

#include <stdint.h>

namespace vgui
{

// VGUI passes the address of its internal VPanel across module boundaries.
typedef uintptr_t VPANEL;

}

#endif
