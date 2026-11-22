// Regenerates resources/appicon.ico (and appicon.png) from the in-app SVG logo.
// Run once with:  WeiIconGen [output.ico]
// The ICO container is written by hand so no external image library is needed.
#include "SvgIcons.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QPainter>
#include <QRectF>
#include <QSvgRenderer>
#include <QString>
#include <QVector>

#include <cstdio>

namespace {
struct Entry {
    QByteArray png;
    int size = 0;
};

void put16(QByteArray& out, quint16 v) {
    out.append(static_cast<char>(v & 0xff));
    out.append(static_cast<char>((v >> 8) & 0xff));
}
void put32(QByteArray& out, quint32 v) {
    for (int i = 0; i < 4; ++i)
        out.append(static_cast<char>((v >> (8 * i)) & 0xff));
}
} // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);

    const QString outPath = argc > 1 ? QString::fromLocal8Bit(argv[1])
                                     : QStringLiteral("resources/appicon.ico");
    const QString pngPath = QFileInfo(outPath).absolutePath() + QStringLiteral("/appicon.png");

    const QString svg = SvgIcons::logoDocument();
    const int sizes[] = { 16, 20, 24, 32, 40, 48, 64, 128, 256 };
    QVector<Entry> entries;
    for (int size : sizes) {
        QImage image(size, size, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QSvgRenderer renderer(svg.toUtf8());
        QPainter painter(&image);
        painter.setRenderHint(QPainter::Antialiasing, true);
        renderer.render(&painter, QRectF(0, 0, size, size));
        painter.end();

        QBuffer buffer;
        buffer.open(QIODevice::WriteOnly);
        image.save(&buffer, "PNG");
        entries.append({ buffer.data(), size });
    }

    QByteArray ico;
    put16(ico, 0);                 // reserved
    put16(ico, 1);                 // type: icon
    put16(ico, static_cast<quint16>(entries.size()));
    quint32 offset = 6 + 16 * static_cast<quint32>(entries.size());
    for (const Entry& entry : entries) {
        const quint8 dim = entry.size >= 256 ? 0 : static_cast<quint8>(entry.size);
        ico.append(static_cast<char>(dim));   // width
        ico.append(static_cast<char>(dim));   // height
        ico.append(char(0));                  // palette size
        ico.append(char(0));                  // reserved
        put16(ico, 1);                        // colour planes
        put16(ico, 32);                       // bits per pixel
        put32(ico, static_cast<quint32>(entry.png.size()));
        put32(ico, offset);
        offset += static_cast<quint32>(entry.png.size());
    }
    for (const Entry& entry : entries)
        ico.append(entry.png);

    QFile icoFile(outPath);
    if (!icoFile.open(QIODevice::WriteOnly) || icoFile.write(ico) != ico.size()) {
        std::fprintf(stderr, "Failed to write %s\n", outPath.toUtf8().constData());
        return 1;
    }
    QFile pngFile(pngPath);
    if (pngFile.open(QIODevice::WriteOnly))
        pngFile.write(entries.last().png);

    std::printf("Wrote %s (%zu bytes) and %s\n", outPath.toUtf8().constData(),
                static_cast<size_t>(ico.size()), pngPath.toUtf8().constData());
    return 0;
}
