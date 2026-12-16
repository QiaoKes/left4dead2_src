#pragma once

namespace L4D360UI
{
struct ConfirmationRect
{
    int x, y, w, h;

    constexpr bool Inside(int width, int height) const
    {
        return x >= 0 && y >= 0 && w > 0 && h > 0 && x <= width - w && y <= height - h;
    }

    constexpr bool Separate(ConfirmationRect other) const
    {
        return x + w <= other.x || other.x + other.w <= x ||
               y + h <= other.y || other.y + other.h <= y;
    }
};

struct ConfirmationRow
{
    int okX, okWidth, cancelX, cancelWidth;
};

// Inputs are already scaled to pixels. A zero width means the control is absent.
constexpr ConfirmationRow LayoutConfirmationRow( int dialog, int gap, int minimum,
    int ok, int cancel, int rightInset )
{
    if ( ok && ok < minimum ) ok = minimum;
    if ( cancel && cancel < minimum ) cancel = minimum;
    const int space = dialog - 2 * gap;
    if ( !ok || !cancel )
    {
        if ( ok > space ) ok = space;
        if ( cancel > space ) cancel = space;
        return { ( dialog - ok ) / 2, ok, ( dialog - cancel ) / 2, cancel };
    }

    // Keep the shorter label intact if the other one is unusually long.
    const int available = space - gap;
    if ( ok + cancel > available )
    {
        if ( ok < available / 2 ) cancel = available - ok;
        else if ( cancel < available / 2 ) ok = available - cancel;
        else { ok = available / 2; cancel = available - ok; }
    }
    const int width = ok + gap + cancel;
    const int left = rightInset && width + rightInset <= space
        ? dialog - gap - rightInset - width : ( dialog - width ) / 2;
    return { left, ok, left + ok + gap, cancel };
}
}
