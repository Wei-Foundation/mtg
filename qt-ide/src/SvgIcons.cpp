#include "SvgIcons.h"

#include "HiDPI.h"

#include <QByteArray>
#include <QPainter>
#include <QRectF>
#include <QSvgRenderer>

namespace SvgIcons {
namespace {

QString body(Id id) {
    switch (id) {
    case Id::New:      return QStringLiteral("<path d='M14 2H6a2 2 0 0 0-2 2v16a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2V8z'/><path d='M14 2v6h6'/><path d='M12 18v-6M9 15h6'/>");
    case Id::Open:     return QStringLiteral("<path d='M3 7a2 2 0 0 1 2-2h4l2 2h8a2 2 0 0 1 2 2v9a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z'/><path d='M3 11h18'/>");
    case Id::Save:     return QStringLiteral("<path d='M19 21H5a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h11l5 5v11a2 2 0 0 1-2 2z'/><path d='M17 21v-8H7v8M7 3v5h8'/>");
    case Id::Play:     return QStringLiteral("<path d='M7 4.5v15l12-7.5z' fill='{C}' stroke='none'/><circle cx='12' cy='12' r='10' stroke='{C}' stroke-opacity='.35'/>");
    case Id::Build:    return QStringLiteral("<rect x='5' y='5' width='14' height='14' rx='2'/><rect x='9' y='9' width='6' height='6' rx='1'/><path d='M9 1v3M15 1v3M9 20v3M15 20v3M1 9h3M1 15h3M20 9h3M20 15h3'/>");
    case Id::Run:      return QStringLiteral("<rect x='2' y='4' width='20' height='16' rx='2'/><path d='M6 9l3 3-3 3M11 15h6'/>");
    case Id::Verify:   return QStringLiteral("<circle cx='12' cy='12' r='9'/><path d='M8 12.2l2.7 2.7L16.5 9'/>");
    case Id::Settings: return QStringLiteral("<circle cx='12' cy='12' r='3'/><path d='M19.1 14.5a1.7 1.7 0 0 0 .3 1.9l.1.1a2 2 0 1 1-2.8 2.8l-.1-.1a1.7 1.7 0 0 0-1.9-.3 1.7 1.7 0 0 0-1 1.5v.2a2 2 0 1 1-4 0v-.1a1.7 1.7 0 0 0-1.1-1.5 1.7 1.7 0 0 0-1.9.3l-.1.1a2 2 0 1 1-2.8-2.8l.1-.1a1.7 1.7 0 0 0 .3-1.9 1.7 1.7 0 0 0-1.5-1H3a2 2 0 1 1 0-4h.1a1.7 1.7 0 0 0 1.5-1.1 1.7 1.7 0 0 0-.3-1.9l-.1-.1a2 2 0 1 1 2.8-2.8l.1.1a1.7 1.7 0 0 0 1.9.3H9a1.7 1.7 0 0 0 1-1.5V3a2 2 0 1 1 4 0v.1a1.7 1.7 0 0 0 1 1.5 1.7 1.7 0 0 0 1.9-.3l.1-.1a2 2 0 1 1 2.8 2.8l-.1.1a1.7 1.7 0 0 0-.3 1.9V9a1.7 1.7 0 0 0 1.5 1H21a2 2 0 1 1 0 4h-.1a1.7 1.7 0 0 0-1.5 1z'/>");
    case Id::Theme:    return QStringLiteral("<path d='M20.5 13.2A8.5 8.5 0 1 1 10.8 3.5a6.7 6.7 0 0 0 9.7 9.7z'/><path d='M17 3v3M15.5 4.5h3'/>");
    case Id::Minimize: return QStringLiteral("<path d='M5 12h14'/>");
    case Id::Maximize: return QStringLiteral("<rect x='4.5' y='4.5' width='15' height='15' rx='1.5'/>");
    case Id::Restore:  return QStringLiteral("<rect x='8' y='8' width='12' height='12' rx='1.5'/><path d='M16 8V5a1 1 0 0 0-1-1H5a1 1 0 0 0-1 1v10a1 1 0 0 0 1 1h3'/>");
    case Id::Close:    return QStringLiteral("<path d='M18 6L6 18M6 6l12 12'/>");
    case Id::Menu:     return QStringLiteral("<path d='M3 6h18M3 12h18M3 18h18'/>");
    case Id::Search:   return QStringLiteral("<circle cx='10.8' cy='10.8' r='6.8'/><path d='M20 20l-4.3-4.3'/>");
    case Id::Files:    return QStringLiteral("<path d='M3 7a2 2 0 0 1 2-2h4l2 2h8a2 2 0 0 1 2 2v9a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z'/><path d='M3 10h18'/>");
    case Id::Examples: return QStringLiteral("<path d='M4 19.2A2.2 2.2 0 0 1 6.2 17H20'/><path d='M6.2 2H20v20H6.2A2.2 2.2 0 0 1 4 19.8V4.2A2.2 2.2 0 0 1 6.2 2z'/><path d='M9 7h7M9 11h5'/>");
    case Id::Outline:  return QStringLiteral("<path d='M9 6h12M9 12h12M9 18h12M3.5 6h.01M3.5 12h.01M3.5 18h.01'/>");
    case Id::Output:   return QStringLiteral("<rect x='2' y='4' width='20' height='16' rx='2'/><path d='M6 9l3 3-3 3M11 15h6'/>");
    case Id::Problems: return QStringLiteral("<path d='M10.3 3.9L1.9 18a2 2 0 0 0 1.7 3h16.8a2 2 0 0 0 1.7-3L13.7 3.9a2 2 0 0 0-3.4 0z'/><path d='M12 9v4M12 17h.01'/>");
    case Id::Norm:     return QStringLiteral("<path d='M3 12a9 9 0 0 1 15.3-6.4L21 8'/><path d='M21 3v5h-5M21 12a9 9 0 0 1-15.3 6.4L3 16'/><path d='M3 21v-5h5'/>");
    case Id::Book:     return QStringLiteral("<path d='M4 19.2A2.2 2.2 0 0 1 6.2 17H20'/><path d='M6.2 2H20v20H6.2A2.2 2.2 0 0 1 4 19.8V4.2A2.2 2.2 0 0 1 6.2 2z'/><path d='M10 7l4 2-4 2z'/>");
    case Id::Pipeline: return QStringLiteral("<circle cx='5' cy='6' r='2'/><circle cx='12' cy='12' r='2'/><circle cx='19' cy='6' r='2'/><circle cx='19' cy='18' r='2'/><path d='M6.7 6.9l3.8 3.8M13.7 11.1l3.6-3.6M13.4 13.4l3.9 3.3'/>");
    case Id::Help:     return QStringLiteral("<circle cx='12' cy='12' r='9'/><path d='M9.4 9.2a2.7 2.7 0 0 1 5.2 1c0 1.8-2.6 2.1-2.6 3.8M12 17.2h.01'/>");
    case Id::Chevron:  return QStringLiteral("<path d='M6 9l6 6 6-6'/>");
    case Id::Dot:      return QStringLiteral("<circle cx='12' cy='12' r='5.5' fill='{C}' stroke='none'/>");
    case Id::Spinner:  return QStringLiteral("<path d='M12 2.5a9.5 9.5 0 0 1 9.5 9.5' stroke='{C}' stroke-width='2.6'/>");
    case Id::Error:    return QStringLiteral("<circle cx='12' cy='12' r='9'/><path d='M15 9l-6 6M9 9l6 6'/>");
    case Id::Warning:  return QStringLiteral("<path d='M10.3 3.9L1.9 18a2 2 0 0 0 1.7 3h16.8a2 2 0 0 0 1.7-3L13.7 3.9a2 2 0 0 0-3.4 0z'/><path d='M12 9v4M12 17h.01'/>");
    case Id::Success:  return QStringLiteral("<circle cx='12' cy='12' r='9'/><path d='M8 12.2l2.7 2.7L16.5 9'/>");
    case Id::Clock:    return QStringLiteral("<circle cx='12' cy='12' r='9'/><path d='M12 7v5.3l3.3 2'/>");
    case Id::Chip:     return QStringLiteral("<rect x='6' y='6' width='12' height='12' rx='2'/><path d='M9 1v4M15 1v4M9 19v4M15 19v4M1 9h4M1 15h4M19 9h4M19 15h4'/>");
    case Id::Target:   return QStringLiteral("<circle cx='12' cy='12' r='9'/><circle cx='12' cy='12' r='5'/><circle cx='12' cy='12' r='1.2' fill='{C}' stroke='none'/>");
    case Id::Globe:    return QStringLiteral("<circle cx='12' cy='12' r='9'/><path d='M3 12h18M12 3c2.8 2.5 4.2 5.5 4.2 9s-1.4 6.5-4.2 9c-2.8-2.5-4.2-5.5-4.2-9S9.2 5.5 12 3z'/>");
    case Id::Cursor:   return QStringLiteral("<path d='M4.5 3.5l6.5 16 2.2-6.4 6.3-2.1z'/>");
    case Id::Encoding: return QStringLiteral("<path d='M8 4H5a2 2 0 0 0-2 2v12a2 2 0 0 0 2 2h3M16 4h3a2 2 0 0 1 2 2v12a2 2 0 0 1-2 2h-3'/><path d='M9 12h6'/>");
    case Id::Lines:    return QStringLiteral("<path d='M9 6h12M9 12h12M9 18h12M3.5 6h.01M3.5 12h.01M3.5 18h.01'/>");
    case Id::Folder:   return QStringLiteral("<path d='M3 7a2 2 0 0 1 2-2h4l2 2h8a2 2 0 0 1 2 2v9a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z'/>");
    case Id::Code:     return QStringLiteral("<path d='M8 8l-4 4 4 4M16 8l4 4-4 4M14 4l-4 16'/>");
    case Id::Check:    return QStringLiteral("<path d='M20 6L9 17l-5-5'/>");
    case Id::EmptyBox: return QStringLiteral("<path d='M3 8l9-5 9 5v9l-9 5-9-5z'/><path d='M3 8l9 5 9-5M12 13v9'/><path d='M8 3.5l9 5'/>");
    case Id::Rocket:   return QStringLiteral("<path d='M5 15c-1.5 1.5-2 5-2 5s3.5-.5 5-2'/><path d='M9 15l-2-2c2-6 6-9 13-9 0 7-3 11-9 13z'/><circle cx='15' cy='9' r='1.6'/>");
    default:           return QStringLiteral("<circle cx='12' cy='12' r='8'/>");
    }
}

QString wrap(const QString& inner, const QColor& color) {
    return QStringLiteral("<svg xmlns='http://www.w3.org/2000/svg' width='24' height='24' "
                          "viewBox='0 0 24 24' fill='none' stroke='") + color.name()
        + QStringLiteral("' stroke-width='1.7' stroke-linecap='round' stroke-linejoin='round'>")
        + inner + QStringLiteral("</svg>");
}

} // namespace

QString document(Id id, const QColor& color, int rotate) {
    if (id == Id::Wei) return logoDocument();
    QString inner = body(id);
    inner.replace(QStringLiteral("{C}"), color.name());
    if (rotate)
        inner = QStringLiteral("<g transform='rotate(%1 12 12)'>").arg(rotate) + inner + QStringLiteral("</g>");
    return wrap(inner, color);
}

QPixmap render(const QString& svgText, int size, qreal dpr) {
    QSvgRenderer renderer(svgText.toUtf8());
    if (!renderer.isValid()) return QPixmap();
    QPixmap pm(static_cast<int>(size * dpr), static_cast<int>(size * dpr));
    pm.fill(Qt::transparent);
    QPainter painter(&pm);
    renderer.render(&painter);
    painter.end();
    pm.setDevicePixelRatio(dpr);
    return pm;
}

QPixmap renderSize(const QString& svgText, int width, int height, qreal dpr) {
    QSvgRenderer renderer(svgText.toUtf8());
    if (!renderer.isValid()) return QPixmap();
    QPixmap pm(static_cast<int>(width * dpr), static_cast<int>(height * dpr));
    pm.fill(Qt::transparent);
    QPainter painter(&pm);
    renderer.render(&painter, QRectF(0, 0, width * dpr, height * dpr));
    painter.end();
    pm.setDevicePixelRatio(dpr);
    return pm;
}

QPixmap pixmap(Id id, const QColor& color, int size, qreal dpr) {
    return render(document(id, color), size, dpr);
}

QIcon icon(Id id, const QColor& color, int size) {
    return QIcon(pixmap(id, color, size, hidpi::dpr()));
}

QString logoDocument() {
    return QStringLiteral(R"SVG(
<svg xmlns='http://www.w3.org/2000/svg' width='48' height='48' viewBox='0 0 48 48'>
  <defs>
    <linearGradient id='wg' x1='0' y1='0' x2='1' y2='1'>
      <stop offset='0' stop-color='#7c6cff'/><stop offset='.55' stop-color='#5b57d6'/><stop offset='1' stop-color='#35b9c6'/>
    </linearGradient>
    <linearGradient id='ws' x1='0' y1='0' x2='0' y2='1'>
      <stop offset='0' stop-color='#ffffff' stop-opacity='.28'/><stop offset='1' stop-color='#ffffff' stop-opacity='0'/>
    </linearGradient>
  </defs>
  <rect x='1' y='1' width='46' height='46' rx='13' fill='url(#wg)'/>
  <path d='M1 14a13 13 0 0 1 13-13h20a13 13 0 0 1 13 13v7H1z' fill='url(#ws)'/>
  <g stroke='#ffffff' stroke-width='2.6' stroke-linecap='round' stroke-linejoin='round' fill='none'>
    <path d='M12 15h24M24 15v20M15 25l9 10 9-10'/>
    <circle cx='24' cy='11' r='1.7' fill='#ffffff' stroke='none'/>
  </g>
</svg>)SVG");
}

QString emptyDocument(const QColor& color) {
    QString s = QStringLiteral(R"SVG(
<svg xmlns='http://www.w3.org/2000/svg' width='160' height='130' viewBox='0 0 160 130' fill='none'>
  <circle cx='80' cy='62' r='50' fill='{C}' fill-opacity='.07'/>
  <circle cx='80' cy='62' r='37' stroke='{C}' stroke-opacity='.22' stroke-dasharray='4 6'/>
  <rect x='49' y='34' width='62' height='70' rx='8' fill='#ffffff' stroke='{C}' stroke-opacity='.45' stroke-width='2'/>
  <path d='M62 52h36M62 64h36M62 76h22' stroke='{C}' stroke-opacity='.5' stroke-width='3' stroke-linecap='round'/>
  <circle cx='113' cy='91' r='16' fill='#ffffff' stroke='{C}' stroke-width='2.5'/>
  <path d='M124 102l10 10' stroke='{C}' stroke-width='3' stroke-linecap='round'/>
  <path d='M107 91l4 4 8-8' stroke='{C}' stroke-width='2.5' stroke-linecap='round' stroke-linejoin='round'/>
  <path d='M22 34l3 6 6 3-6 3-3 6-3-6-6-3 6-3z' fill='{C}' fill-opacity='.45'/>
  <path d='M138 28l2 4 4 2-4 2-2 4-2-4-4-2 4-2z' fill='{C}' fill-opacity='.3'/>
</svg>)SVG");
    s.replace(QStringLiteral("{C}"), color.name());
    return s;
}

QString pipelineDocument(const QColor& accent, const QColor& muted, const QColor& text) {
    QString s = QStringLiteral(R"SVG(
<svg xmlns='http://www.w3.org/2000/svg' width='860' height='116' viewBox='0 0 860 116' fill='none'>
  <rect x='0' y='0' width='860' height='116' rx='12' fill='{B}' fill-opacity='.35'/>
  <g font-family='Microsoft YaHei, Segoe UI, sans-serif' font-size='11' text-anchor='middle'>
    <path d='M46 47H814' stroke='{M}' stroke-opacity='.35' stroke-width='2' stroke-dasharray='5 5'/>
)SVG");
    const char* stages[8] = { "读取源文件", "方言改写", "词法分析", "语法分析",
                              "单态化求值", "类型与可见性", "代码生成", "封装写盘" };
    for (int i = 0; i < 8; ++i) {
        const int x = 46 + i * 110;
        const QString a = accent.name();
        s += QStringLiteral("<circle cx='%1' cy='47' r='17' fill='%2' fill-opacity='%3' stroke='%2' stroke-width='1.5'/>")
                 .arg(x).arg(a).arg(i == 0 ? QStringLiteral("1") : QStringLiteral(".14"));
        const QString fg = (i == 0) ? QStringLiteral("#ffffff") : a;
        s += QStringLiteral("<text x='%1' y='52' fill='%2' font-size='13' font-weight='bold'>%3</text>")
                 .arg(x).arg(fg).arg(i + 1);
        s += QStringLiteral("<text x='%1' y='84' fill='%2' fill-opacity='.82'>%3</text>")
                 .arg(x).arg(text.name()).arg(QString::fromUtf8(stages[i]));
    }
    s += QStringLiteral("</g></svg>");
    s.replace(QStringLiteral("{B}"), accent.name());
    s.replace(QStringLiteral("{M}"), muted.name());
    return s;
}

} // namespace SvgIcons
