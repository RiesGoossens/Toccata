#pragma once
#include <QColor>
#include <QQuickPaintedItem>

namespace toccata {

// A picture for a toolbar button, drawn on a grid of 24 by 24.
class ToolIcon : public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(QString name MEMBER m_name NOTIFY changed)
    Q_PROPERTY(QColor color MEMBER m_color NOTIFY changed)

public:
    explicit ToolIcon(QQuickItem* parent = nullptr);
    void paint(QPainter* painter) override;

Q_SIGNALS:
    void changed();

private:
    QString m_name;
    QColor m_color = Qt::black;
};

} // namespace toccata
