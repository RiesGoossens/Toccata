#include "app/toolicon.h"

#include <QPainter>
#include <QPainterPath>

namespace toccata {
namespace {

struct Picture {
    QPainterPath lines;
    QPainterPath filled;
};

Picture pictureOf(const QString& name)
{
    Picture p;
    const auto polygon = [](std::initializer_list<QPointF> points, bool closed = true) {
        QPainterPath path;
        path.addPolygon(QPolygonF(QList<QPointF>(points)));
        if (closed)
            path.closeSubpath();
        return path;
    };
    if (name == QLatin1String("new")) {
        p.lines.addPath(polygon({{6, 3.5}, {14, 3.5}, {18, 7.5}, {18, 20.5}, {6, 20.5}}));
        p.lines.addPath(polygon({{14, 3.5}, {14, 7.5}, {18, 7.5}}, false));
    } else if (name == QLatin1String("open")) {
        p.lines.addPath(polygon({{3.5, 19}, {3.5, 5.5}, {9.5, 5.5}, {11.5, 8}, {20.5, 8}, {20.5, 19}}));
    } else if (name == QLatin1String("save")) {
        p.lines.addPath(polygon({{4.5, 4.5}, {16.5, 4.5}, {19.5, 7.5}, {19.5, 19.5}, {4.5, 19.5}}));
        p.lines.addPath(polygon({{8, 4.5}, {8, 9}, {15, 9}, {15, 4.5}}, false));
        p.lines.addPath(polygon({{7.5, 19.5}, {7.5, 13.5}, {16.5, 13.5}, {16.5, 19.5}}, false));
    } else if (name == QLatin1String("undo") || name == QLatin1String("redo")) {
        p.lines.addPath(polygon({{8.5, 5}, {4.5, 9}, {8.5, 13}}, false));
        p.lines.moveTo(4.5, 9);
        p.lines.lineTo(14.5, 9);
        p.lines.cubicTo(21.2, 9, 21.2, 18.5, 14.5, 18.5);
        p.lines.lineTo(9.5, 18.5);
        if (name == QLatin1String("redo"))
            p.lines = QTransform(-1, 0, 0, 1, 24, 0).map(p.lines);
    } else if (name == QLatin1String("rewind")) {
        p.lines.addPath(polygon({{6, 5.5}, {6, 18.5}}, false));
        p.lines.addPath(polygon({{18, 6}, {18, 18}, {9.5, 12}}));
    } else if (name == QLatin1String("play")) {
        p.filled = polygon({{7, 4.5}, {7, 19.5}, {19.5, 12}});
    } else if (name == QLatin1String("stop")) {
        p.filled.addRect(6, 6, 12, 12);
    } else if (name == QLatin1String("tie")) {
        p.filled.moveTo(4, 14.5);
        p.filled.cubicTo(8, 8, 16, 8, 20, 14.5);
        p.filled.cubicTo(16, 10.2, 8, 10.2, 4, 14.5);
    } else if (name == QLatin1String("close")) {
        p.lines.addPath(polygon({{6.5, 6.5}, {17.5, 17.5}}, false));
        p.lines.addPath(polygon({{17.5, 6.5}, {6.5, 17.5}}, false));
    } else if (name == QLatin1String("minimize")) {
        p.lines.addPath(polygon({{5, 12}, {19, 12}}, false));
    } else if (name == QLatin1String("maximize")) {
        p.lines.addRoundedRect(5.5, 5.5, 13, 13, 1.5, 1.5);
    } else if (name == QLatin1String("restore")) {
        p.lines.addRoundedRect(5, 8.5, 10.5, 10.5, 1.5, 1.5);
        p.lines.addPath(polygon({{8.5, 5}, {19, 5}, {19, 15.5}}, false));
    }
    return p;
}

} // namespace

ToolIcon::ToolIcon(QQuickItem* parent) : QQuickPaintedItem(parent)
{
    connect(this, &ToolIcon::changed, this, [this] { update(); });
}

void ToolIcon::paint(QPainter* painter)
{
    const Picture picture = pictureOf(m_name);
    painter->setRenderHint(QPainter::Antialiasing);
    painter->scale(width() / 24, height() / 24);
    painter->strokePath(picture.lines, QPen(m_color, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter->fillPath(picture.filled, m_color);
}

} // namespace toccata
