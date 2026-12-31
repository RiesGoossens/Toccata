#include "app/toolicon.h"

#include "app/iconpaths.h"

#include <QPainter>
#include <QPainterPath>

namespace toccata {
namespace {

struct Picture {
    QPainterPath lines;
    QPainterPath filled;
};

// Reads one of the paths in iconpaths.h.
QPainterPath parsed(const char* text)
{
    QPainterPath path;
    const QList<QByteArray> words = QByteArray(text).split(' ');
    qsizetype at = 0;
    const auto point = [&] {
        const QPointF p(words[at].toDouble(), words[at + 1].toDouble());
        at += 2;
        return p;
    };
    while (at < words.size()) {
        switch (words[at++][0]) {
        case 'M': path.moveTo(point()); break;
        case 'L': path.lineTo(point()); break;
        case 'C': {
            const QPointF a = point(), b = point(), c = point();
            path.cubicTo(a, b, c);
            break;
        }
        case 'Q': {
            const QPointF a = point(), b = point();
            path.quadTo(a, b);
            break;
        }
        case 'Z': path.closeSubpath(); break;
        }
    }
    return path;
}

Picture pictureOf(const QString& name)
{
    Picture p;
    for (const IconPath& icon : iconPaths) {
        if (name == QLatin1String(icon.name)) {
            p.lines = parsed(icon.path);
            if (name == QLatin1String("play") || name == QLatin1String("stop"))
                p.filled = p.lines;
            return p;
        }
    }
    if (name == QLatin1String("tie")) {
        p.filled.moveTo(3, 15);
        p.filled.cubicTo(8, 7.5, 16, 7.5, 21, 15);
        p.filled.cubicTo(16, 10, 8, 10, 3, 15);
    } else if (name == QLatin1String("minimize")) {
        p.lines.moveTo(5, 12);
        p.lines.lineTo(19, 12);
    } else if (name == QLatin1String("maximize")) {
        p.lines.addRoundedRect(5.5, 5.5, 13, 13, 2, 2);
    } else if (name == QLatin1String("restore")) {
        p.lines.addRoundedRect(5, 8.5, 10.5, 10.5, 2, 2);
        p.lines.moveTo(8.5, 5);
        p.lines.lineTo(17, 5);
        p.lines.quadTo(19, 5, 19, 7);
        p.lines.lineTo(19, 15.5);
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
    painter->strokePath(picture.lines, QPen(m_color, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter->fillPath(picture.filled, m_color);
}

} // namespace toccata
