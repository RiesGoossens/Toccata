#pragma once
#include "layout/layout.h"

#include <QFont>
#include <QPainter>

namespace toccata {

// Loads the bundled music font. Call once, after QGuiApplication exists.
void loadMusicFont();

struct PaintColors {
    QColor ink = Qt::black;
};

// Draws a layout in staff spaces; scale the painter first. Used for the screen, images and, later, print.
void paintLayout(QPainter& painter, const Layout& layout, const PaintColors& colors);

// Draws one symbol of the music font in the middle of a box, at a size where notes with
// flags fit.
void paintSymbol(QPainter& painter, char32_t symbol, const QRectF& box, const QColor& color);

} // namespace toccata
