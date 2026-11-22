#pragma once

#include <QtGlobal>

// HiDPI helpers. Qt 6 handles per-monitor DPI awareness automatically on
// Windows, but we need two extra things for crisp SVG artwork:
//   1) a PassThrough rounding policy so 125%/150% are not rounded to integers;
//   2) every SVG pixmap must be rasterised at the *current* device pixel ratio
//      instead of a hard-coded 2.0.
namespace hidpi {

// Call BEFORE constructing QApplication. forcedDpr100: 0 = auto (system),
// otherwise a percentage, e.g. 150 => QT_SCALE_FACTOR=1.5 (useful for testing).
void configure(int forcedDpr100 = 0);

// Current device pixel ratio (always >= 1.0). Safe before QApplication exists.
qreal dpr();

// Logical pixels -> device pixels, rounded up.
int px(int logical);

} // namespace hidpi
