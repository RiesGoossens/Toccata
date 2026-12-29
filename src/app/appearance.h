#pragma once
#include <QObject>

namespace toccata {

// How the app looks: zoom, size of the interface, contrast, and whether the Keypad is open.
// Remembered between sessions.
class Appearance : public QObject {
    Q_OBJECT
    Q_PROPERTY(double zoom READ zoom NOTIFY changed)
    Q_PROPERTY(double size READ size NOTIFY changed)
    Q_PROPERTY(bool highContrast READ highContrast NOTIFY changed)
    Q_PROPERTY(bool keypad READ keypad NOTIFY changed)

public:
    explicit Appearance(const QString& folder);

    double zoom() const { return m_zoom / 100.0; } // of the score
    double size() const { return m_size / 100.0; } // of everything else
    bool highContrast() const { return m_highContrast; }
    bool keypad() const { return m_keypad; }

    // One step larger or smaller, or back to normal with 0. Return the new percentage.
    int changeZoom(int by);
    int changeSize(int by);
    void setHighContrast(bool on);
    void setKeypad(bool open);

Q_SIGNALS:
    void changed();

private:
    void store(const char* name, const QVariant& value);

    QString m_file;
    int m_zoom = 100;
    int m_size = 100;
    bool m_highContrast = false;
    bool m_keypad = false;
};

} // namespace toccata
