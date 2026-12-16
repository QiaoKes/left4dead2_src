#pragma once

namespace L4D360UI
{
// A settings panel either holds its own KeyValues copy or borrows one from
// the active match. Never dereference a borrowed pointer to check its owner.
template <class Settings, class Session>
bool SettingsAreCurrent( const Settings *settings, bool borrowed, Session *session )
{
    return settings && ( !borrowed || ( session && session->GetSessionSettings() == settings ) );
}

// Take the close request once. A base panel callback can replace the session
// before the caller actually closes it, so return its identity for rechecking.
template <class Settings, class Session>
Session *DetachSettings( Settings *&settings, bool borrowed, bool &closeOnExit, Session *session )
{
    const bool close = closeOnExit && borrowed && SettingsAreCurrent( settings, borrowed, session );
    closeOnExit = false;
    settings = nullptr;
    return close ? session : nullptr;
}
}
