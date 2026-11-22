#pragma once

#include <QWindow>

// Small native window effects that Qt Widgets does not expose directly.
namespace windowfx {

// Ask DWM to draw real Windows 11 rounded corners on the top-level window.
// Maximised windows must opt out, otherwise the OS leaves a visible gap.
void applyNativeCorner(WId id, bool maximized);

} // namespace windowfx
