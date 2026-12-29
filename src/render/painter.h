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

} // namespace toccata
