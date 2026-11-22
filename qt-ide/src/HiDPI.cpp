#include "HiDPI.h"

#include <QByteArray>
#include <QGuiApplication>

#include <cmath>

namespace hidpi {

void configure(int forcedDpr100) {
    // Keep fractional scale factors (1.25, 1.5, 1.75, ...) instead of letting
    // Qt round them to the nearest integer. Must be called before QGuiApplication.
#if defined(QT_VERSION) && QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    QGuiApplication::setHighDpiScaleFactorRoundingPolicy(
        Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
#endif
    if (forcedDpr100 > 0 && forcedDpr100 != 100) {
        const QByteArray factor = QByteArray::number(forcedDpr100 / 100.0, 'f', 3);
        qputenv("QT_SCALE_FACTOR", factor);
    }
}

qreal dpr() {
    if (!qApp) return 1.0;
    const qreal ratio = qApp->devicePixelRatio();
    return ratio > 0.0 ? ratio : 1.0;
}

int px(int logical) {
    return static_cast<int>(std::ceil(static_cast<qreal>(logical) * dpr()));
}

} // namespace hidpi
