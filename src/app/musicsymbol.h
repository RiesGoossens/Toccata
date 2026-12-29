#pragma once
#include <QColor>
#include <QQuickPaintedItem>

namespace toccata {

// One symbol of the music font, centred.
class MusicSymbol : public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(int symbol MEMBER m_symbol NOTIFY changed)
    Q_PROPERTY(QColor color MEMBER m_color NOTIFY changed)

public:
    explicit MusicSymbol(QQuickItem* parent = nullptr);
    void paint(QPainter* painter) override;

Q_SIGNALS:
    void changed();

private:
    int m_symbol = 0;
    QColor m_color = Qt::black;
};

} // namespace toccata
