#pragma once
#ifdef L4D2_REPLAY_TRACE
namespace ReplayTrace
{
enum Stage { Queue, External, Dynamic, Instances, State, Targets, Copy, Studio, Draw, Present, Count };
struct Sample { long long ticks[Count]; unsigned commands; };
#ifdef REPLAY_TRACE_EXPORT
#define REPLAY_API __declspec(dllexport)
#else
#define REPLAY_API __declspec(dllimport)
#endif
REPLAY_API void Begin( Sample &data, long long start );
REPLAY_API void End( long long stop );
REPLAY_API Stage Switch( Stage next );
REPLAY_API Stage Command( const char *name );
struct Scope
{
    Stage old;
    explicit Scope( Stage next ) : old( Switch( next ) ) {}
    explicit Scope( const char *name ) : old( Command( name ) ) {}
    ~Scope() { Switch( old ); }
};
}
#define REPLAY_SCOPE(stage) ReplayTrace::Scope replayScope( ReplayTrace::stage )
#else
#define REPLAY_SCOPE(stage) ((void)0)
#endif
