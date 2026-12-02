#pragma once

#include "showstate.h"

// How the output window is shown; window and off exist for debugging in rehearsal only.
enum class OutputPresentation { fullscreen, window, off };

// Concert always puts the picture on the projector, whatever rehearsal asked for.
inline OutputPresentation effectivePresentation(OutputPresentation requested, Mode mode)
{
    return mode == Mode::concert ? OutputPresentation::fullscreen : requested;
}
