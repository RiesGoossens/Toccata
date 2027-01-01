#include "render/painter.h"

#include <QFontDatabase>
#include <QHash>
#include <QFontMetricsF>
#include <QPainterPath>
#include <QRawFont>
#include <cmath>
#include <limits>

namespace toccata {
namespace {

QRawFont& musicFont()
{
    static QRawFont font;
    return font;
}

const QPainterPath& outlineOf(char32_t symbol)
{
    // Outlines rather than text: they scale smoothly and do not depend on the system's text engine.
    static QHash<char32_t, QPainterPath> cache;
    auto path = cache.find(symbol);
    if (path == cache.end()) {
        const QList<quint32> glyphs = musicFont().glyphIndexesForString(QString::fromUcs4(&symbol, 1));
        // The font was loaded large so that its outline is precise. One em is four staff spaces.
        const double scale = 4 / musicFont().pixelSize();
        const QPainterPath outline = glyphs.isEmpty() ? QPainterPath() : musicFont().pathForGlyph(glyphs.front());
        path = cache.insert(symbol, QTransform::fromScale(scale, scale).map(outline));
    }
    return *path;
}

void paintGlyph(QPainter& painter, char32_t symbol, QPointF at, double size, double turn)
{
    const QPainterPath& path = outlineOf(symbol);
    if (size == 1 && turn == 0)
        painter.fillPath(path.translated(at), painter.brush());
    else
        painter.fillPath((QTransform::fromScale(size, size) * QTransform().rotate(turn) * QTransform::fromTranslate(at.x(), at.y())).map(path), painter.brush());
}

} // namespace

void loadScoreFonts()
{
    if (!musicFont().isValid()) {
        musicFont() = QRawFont(QStringLiteral(":/resources/fonts/Leland.otf"), 1000, QFont::PreferNoHinting);
        for (const char* style : {"Roman", "Bold"}) {
            if (QFontDatabase::addApplicationFont(QStringLiteral(":/resources/fonts/Edwin-%1.otf").arg(QLatin1String(style))) < 0)
                qFatal("The text font could not be loaded.");
        }
    }
    if (!musicFont().isValid())
        qFatal("The music font could not be loaded.");
}

void paintSymbol(QPainter& painter, char32_t symbol, const QRectF& box, const QColor& color)
{
    const QPainterPath& path = outlineOf(symbol);
    const double size = box.height() / 6;
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.translate(box.center());
    painter.scale(size, size);
    // Notes stand with their heads on one line, as if they were all on the same staff line.
    const bool note = symbol >= 0xE1D2 && symbol <= 0xE1DC;
    const QPointF middle = path.boundingRect().center();
    painter.translate(-middle.x(), note ? 1.4 : -middle.y());
    painter.fillPath(path, color);
    painter.restore();
}

namespace {

// Draws what stands between two heights.
void paintBetween(QPainter& painter, const Layout& layout, const PaintColors& colors, double top, double bottom)
{
    const auto away = [&](const Point& p) { return p.y < top || p.y >= bottom; };
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setBrush(colors.ink);

    for (const Line& l : layout.lines) {
        if (away(l.from))
            continue;
        painter.setPen(QPen(colors.of(l.tone), l.width, Qt::SolidLine, Qt::FlatCap));
        painter.drawLine(QPointF(l.from.x, l.from.y), QPointF(l.to.x, l.to.y));
    }
    painter.setPen(Qt::NoPen);
    for (const Beam& b : layout.beams) {
        if (away(b.from))
            continue;
        painter.setBrush(colors.of(b.tone));
        const double half = b.thickness / 2;
        const QPointF corners[] = {{b.from.x, b.from.y - half}, {b.to.x, b.to.y - half},
                                   {b.to.x, b.to.y + half}, {b.from.x, b.from.y + half}};
        painter.drawConvexPolygon(corners, 4);
    }
    for (const Tie& t : layout.ties) {
        if (away(t.from))
            continue;
        const double width = t.to.x - t.from.x;
        const double bend = (t.curvesUp ? -1 : 1) * (t.height > 0 ? t.height : qBound(0.6, width * 0.15, 1.4));
        painter.setBrush(colors.of(t.tone));
        const double thickness = (t.curvesUp ? -1 : 1) * 0.25;
        const auto control = [&](double part, double height) { return QPointF(t.from.x + width * part, t.from.y + (t.to.y - t.from.y) * part + height); };
        QPainterPath path(QPointF(t.from.x, t.from.y));
        path.cubicTo(control(0.25, bend + thickness), control(0.75, bend + thickness), QPointF(t.to.x, t.to.y));
        path.cubicTo(control(0.75, bend), control(0.25, bend), QPointF(t.from.x, t.from.y));
        painter.drawPath(path);
    }
    for (const Glyph& g : layout.glyphs) {
        if (away(g.at))
            continue;
        painter.setBrush(colors.of(g.tone));
        paintGlyph(painter, g.symbol, QPointF(g.at.x, g.at.y), g.scale, g.turn);
    }

    painter.setPen(colors.ink);
    for (const Label& l : layout.labels) {
        if (away(l.at))
            continue;
        // Text engines want sizes of several pixels, so draw large and scale down.
        constexpr double zoom = 20;
        QFont font(QStringLiteral("Edwin"));
        font.setPixelSize(int(std::lround(l.size * zoom)));
        font.setBold(l.bold);
        painter.save();
        painter.scale(1 / zoom, 1 / zoom);
        painter.setFont(font);
        const QString text = QString::fromStdString(l.text);
        const double part = l.align == Label::Left ? 0 : l.align == Label::Center ? 0.5 : 1;
        const double width = part * QFontMetricsF(font).horizontalAdvance(text);
        painter.drawText(QPointF(l.at.x * zoom - width, l.at.y * zoom), text);
        painter.restore();
    }
    painter.restore();
}

} // namespace

void paintLayout(QPainter& painter, const Layout& layout, const PaintColors& colors)
{
    constexpr double endless = std::numeric_limits<double>::infinity();
    paintBetween(painter, layout, colors, -endless, endless);
}

void paintPage(QPainter& painter, const Layout& layout, int page, const PaintColors& colors)
{
    painter.save();
    painter.translate(0, -page * layout.pageHeight);
    paintBetween(painter, layout, colors, page * layout.pageHeight, (page + 1) * layout.pageHeight);
    painter.restore();
}

} // namespace toccata
