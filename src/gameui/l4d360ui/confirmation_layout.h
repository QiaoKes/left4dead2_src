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
}
