#include "app/musicsymbol.h"

#include "render/painter.h"

namespace toccata {

MusicSymbol::MusicSymbol(QQuickItem* parent) : QQuickPaintedItem(parent)
{
    connect(this, &MusicSymbol::changed, this, [this] { update(); });
}

void MusicSymbol::paint(QPainter* painter)
{
    if (m_symbol)
        paintSymbol(*painter, char32_t(m_symbol), boundingRect(), m_color);
}

} // namespace toccata
