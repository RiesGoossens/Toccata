#pragma once
#include "layout/layout.h"

#include <QFont>
#include <QPainter>
#include <array>

namespace toccata {

// Loads the bundled fonts for the music and the text of a score. Call after QGuiApplication exists.
void loadScoreFonts();

struct PaintColors {
    QColor ink = Qt::black;
    // For the second to the fourth voice and for notes out of range. Left out, everything is ink.
    std::array<QColor, 4> tones = {};

    QColor of(Tone tone) const { return tone > 0 && tones[size_t(tone) - 1].isValid() ? tones[size_t(tone) - 1] : ink; }
};

// Draws a layout in staff spaces; scale the painter first. Used for the screen, print and PDF.
void paintLayout(QPainter& painter, const Layout& layout, const PaintColors& colors);

// Draws one page of a layout on paper, with the top of that page at 0.
void paintPage(QPainter& painter, const Layout& layout, int page, const PaintColors& colors);

// Draws one symbol of the music font in the middle of a box, at a size where notes with
// flags fit.
void paintSymbol(QPainter& painter, char32_t symbol, const QRectF& box, const QColor& color);

} // namespace toccata
