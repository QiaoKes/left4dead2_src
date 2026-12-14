#pragma once

#include "mathlib/lightdesc.h"

namespace DX11ModelLight
{
// Provenance lives only in a render-time LightDesc_t, never in BSP flags.
// The low four bits retain their mathlib meaning. StudioRender rebuilds the
// attenuation bits and clears DERIVED_VALUES_CALCED when it copies lights.
constexpr unsigned ScenePoint = 1u << 4;
constexpr unsigned Quadratic = LIGHTTYPE_OPTIMIZATIONFLAGS_HAS_ATTENUATION2;
constexpr unsigned Derived = LIGHTTYPE_OPTIMIZATIONFLAGS_DERIVED_VALUES_CALCED;
static_assert( !( ScenePoint & ( LIGHTTYPE_OPTIMIZATIONFLAGS_HAS_ATTENUATION0 |
                                LIGHTTYPE_OPTIMIZATIONFLAGS_HAS_ATTENUATION1 | Quadratic | Derived ) ) );

inline bool IsScenePoint( const LightDesc_t &light )
{
    return light.m_Type == MATERIAL_LIGHT_POINT &&
           ( light.m_Flags & ~Derived ) == ( ScenePoint | Quadratic ) &&
           light.m_Range > 0 && light.m_Attenuation0 == 0 && light.m_Attenuation1 == 0 &&
           light.m_Attenuation2 > 0;
}
}
