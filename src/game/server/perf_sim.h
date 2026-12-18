#pragma once
#include "tier0/perf_work.h"

namespace SimTrace
{
inline PerfTrace::Work nav, director, manager, bot, path, repath, astar, infected, physics, think, net;
inline std::atomic<unsigned> contacts{}, spawned{}, mobs{}, active{};

inline void Count( std::atomic<unsigned> &value, unsigned amount = 1 )
{
    if ( PerfTrace::Enabled() ) value.fetch_add( amount, std::memory_order_relaxed );
}

inline void Report( int frame, int tick, bool simulating, int before, int after )
{
    auto b = bot.Drain(), p = path.Drain(), r = repath.Drain(), a = astar.Drain(), i = infected.Drain(), ph = physics.Drain(), snd = PerfTrace::sound.Drain();
    PerfTrace::Emit( "PERF_SIM frame=%d tick=%d simulating=%d director_ms=%.4f tempo_prev=%d tempo=%d "
                     "bot_manager_ms=%.4f bot_n=%u bot_ms=%.4f path_n=%u path_ms=%.4f repath_n=%u repath_ms=%.4f astar_n=%u astar_ms=%.4f "
                     "infected_n=%u infected_ms=%.4f "
                     "nav_ms=%.4f physics_ms=%.4f physics_n=%u active_n=%u contact_n=%u think_ms=%.4f net_ms=%.4f "
                     "mob_n=%u spawn_n=%u emit_n=%u emit_ms=%.4f",
                     frame, tick, int( simulating ), director.Drain().ms, before, after,
                     manager.Drain().ms, b.calls, b.ms, p.calls, p.ms, r.calls, r.ms, a.calls, a.ms, i.calls, i.ms,
                     nav.Drain().ms, ph.ms, ph.calls, active.exchange( 0 ), contacts.exchange( 0 ),
                     think.Drain().ms, net.Drain().ms, mobs.exchange( 0 ), spawned.exchange( 0 ), snd.calls, snd.ms );
}
}
