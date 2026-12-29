/*
===========================================================================
Copyright (C) 2015 the OpenMoHAA team

This file is part of OpenMoHAA source code.

OpenMoHAA source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

OpenMoHAA source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with OpenMoHAA source code; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/

// Added in OPM (Android and Steam Deck port): moving between a menu's controls with a D-pad.

#pragma once

#include <cmath>

struct padrect_t {
    float x, y, w, h;
};

// The control a D-pad press leads to from one place (a control, or the pointer: a rectangle
// without a size): the closest one that way, preferring those in line with it. dx and dy are
// -1, 0 or 1, one of them 0. Up and down, with nothing that way, take what is much further
// aside too: the buttons in the corners of the screen. Returns -1 with nothing that way.
inline int UI_PadPick(const padrect_t *rects, int num, int current, const padrect_t& from, int dx, int dy, float aside = 1.5f)
{
    const bool  across    = dx != 0;
    const float sign      = (float)(dx + dy);
    const float fromAlong = across ? from.x + from.w / 2 : from.y + from.h / 2;
    const float fromSide  = across ? from.y + from.h / 2 : from.x + from.w / 2;
    const float fromHalf  = (across ? from.w : from.h) / 2;
    const float fromWide  = (across ? from.h : from.w) / 2;
    int         best      = -1;
    float       bestScore = 0;

    for (int i = 0; i < num; i++) {
        const padrect_t& r = rects[i];
        if (i == current) {
            continue;
        }

        const float half  = (across ? r.w : r.h) / 2;
        const float wide  = (across ? r.h : r.w) / 2;
        const float along = ((across ? r.x : r.y) + half - fromAlong) * sign;
        const float side  = std::fabs((across ? r.y : r.x) + wide - fromSide);
        const float gap   = along - half - fromHalf;      // between their facing edges
        const float off   = side - wide - fromWide;       // out of line by (negative: in line)

        // That way: past this one's edge, or its middle clearly further that way than aside
        if (along <= 1 || (gap < -std::fmin(half, fromHalf) && along < side)) {
            continue;
        }
        // Too far aside to be "that way"
        if (off > 0 && side > along * aside) {
            continue;
        }

        const float score = std::fmax(gap, 0.0f) + (off > 0 ? off * 2 : 0) + side * 0.3f + along * 0.1f;
        if (best == -1 || score < bestScore) {
            best      = i;
            bestScore = score;
        }
    }

    if (best == -1 && !across && aside < 4) {
        return UI_PadPick(rects, num, current, from, dx, dy, 4);
    }

    return best;
}
