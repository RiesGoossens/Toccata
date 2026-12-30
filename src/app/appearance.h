#pragma once
#include <QObject>
#include <QPoint>
#include <optional>

namespace toccata {

// How the app looks: zoom, size of the interface, theme, contrast, and where the Keypad is.
// Remembered between sessions.
class Appearance : public QObject {
    Q_OBJECT
    Q_PROPERTY(double zoom READ zoom NOTIFY changed)
    Q_PROPERTY(double size READ size NOTIFY changed)
    Q_PROPERTY(bool highContrast READ highContrast NOTIFY changed)
    Q_PROPERTY(bool dark READ dark NOTIFY changed)
    Q_PROPERTY(bool darkPaper READ darkPaper NOTIFY changed)
    Q_PROPERTY(bool keypad READ keypad NOTIFY changed)

public:
    enum Theme { System, Light, Dark };

    explicit Appearance(const QString& folder);

    double zoom() const { return m_zoom / 100.0; } // of the score
    double size() const { return m_size / 100.0; } // of everything else
    bool highContrast() const { return m_highContrast; }
    Theme theme() const { return m_theme; }
    // Whether the interface is dark now, whatever decided that.
    bool dark() const;
    // The score's paper. White paper is a choice within the dark theme.
    bool darkPaper() const { return dark() && !m_whitePaper; }
    bool keypad() const { return m_keypad; }

    // One step larger or smaller, or back to normal with 0. Return the new percentage.
    int changeZoom(int by);
    int changeSize(int by);
    void setHighContrast(bool on);
    void setTheme(Theme theme);
    void setWhitePaper(bool white);
    void setKeypad(bool open);
    // Where the Keypad was left, on the whole desktop. Nothing if it was never moved.
    std::optional<QPoint> keypadPlace() const { return m_keypadPlace; }
    void setKeypadPlace(QPoint place);

Q_SIGNALS:
    void changed();

private:
    void tellSystem() const;
    void store(const char* name, const QVariant& value);

    QString m_file;
    int m_zoom = 100;
    int m_size = 100;
    bool m_highContrast = false;
    Theme m_theme = System;
    bool m_whitePaper = false;
    bool m_keypad = false;
    std::optional<QPoint> m_keypadPlace;
};

} // namespace toccata
