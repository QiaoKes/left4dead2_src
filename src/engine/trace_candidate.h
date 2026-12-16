#pragma once

namespace TraceCandidate
{
// GetStaticProp itself looks up the handle serial. Avoid that second lookup
// for dynamic entities, which dominate the local horde trace candidate list.
template<class Manager, class Handle, class Collideable, class Dynamic>
inline bool Resolve( Manager &manager, Handle *entity, Collideable **out, const char **name, Dynamic dynamic )
{
    const bool isStatic = manager.IsStaticProp( entity );
    if ( isStatic )
    {
        *out = manager.GetStaticProp( entity );
        if ( *out )
        {
            if ( name ) *name = "static prop";
            return true;
        }
    }

    // Retain the old fallback for a marked handle without a static object.
    dynamic( entity, out, name );
    return isStatic;
}
}
