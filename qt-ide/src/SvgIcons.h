#pragma once

#include <QColor>
#include <QIcon>
#include <QPixmap>
#include <QString>

namespace SvgIcons {

enum class Id {
    Wei, New, Open, Save, Play, Build, Run, Verify, Settings, Theme,
    Minimize, Maximize, Restore, Close, Menu, Search, Files, Examples, Outline,
    Output, Problems, Norm, Book, Pipeline, Help, Chevron, Dot, Spinner,
    Error, Warning, Success, Clock, Chip, Target, Globe, Cursor, Encoding,
    Lines, Folder, Code, Check, EmptyBox, Rocket
};

// Build a standalone SVG document. `rotate` is used by the busy spinner.
QString document(Id id, const QColor& color, int rotate = 0);

// Render an SVG document (or a built-in icon) to a pixmap.
QPixmap render(const QString& svgText, int size, qreal dpr = 1.0);
QPixmap renderSize(const QString& svgText, int width, int height, qreal dpr = 1.0);
QPixmap pixmap(Id id, const QColor& color, int size = 18, qreal dpr = 1.0);
QIcon icon(Id id, const QColor& color, int size = 18);

// Large decorative artwork (gradient Wei mark, empty-state illustration,
// 8-stage compiler pipeline diagram). These are complete SVG documents.
QString logoDocument();
QString emptyDocument(const QColor& color);
QString pipelineDocument(const QColor& accent, const QColor& muted, const QColor& text);

} // namespace SvgIcons
