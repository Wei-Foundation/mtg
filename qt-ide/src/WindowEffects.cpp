#include "WindowEffects.h"

#ifdef Q_OS_WIN
#include <dwmapi.h>
#include <windows.h>
#endif

namespace windowfx {

void applyNativeCorner(WId id, bool maximized) {
#ifdef Q_OS_WIN
    if (!id) return;
    // DWMWA_WINDOW_CORNER_PREFERENCE = 33 (Windows 10 build 19041+).
    // DWMWCP_DONOTROUND = 1, DWMWCP_ROUND = 2. Using the numeric values keeps
    // this compilable with older MinGW header sets.
    int preference = maximized ? 1 : 2;
    ::DwmSetWindowAttribute(reinterpret_cast<HWND>(id), 33, &preference,
                            sizeof(preference));
#else
    Q_UNUSED(id);
    Q_UNUSED(maximized);
#endif
}

} // namespace windowfx
