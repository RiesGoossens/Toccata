#pragma once
#include "layout/layout.h"
#include "model/score.h"

#include <QObject>
#include <QPageLayout>
#include <QQuickPaintedItem>
#include <QStringList>
#include <QVariantList>
#include <vector>

class QPagedPaintDevice;
class QPrinter;

namespace toccata {

class Controller;

// Behind the page for printing and PDF files: what to print, on which paper, and how it looks.
class PrintScreen : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList rows READ rows NOTIFY changed) // the choices, as {id, label, value}
    Q_PROPERTY(int page READ page NOTIFY changed)          // in the preview, from 0
    Q_PROPERTY(int pages READ pages NOTIFY changed)
    Q_PROPERTY(QString pageText READ pageText NOTIFY changed)
    Q_PROPERTY(QString remark READ remark NOTIFY changed)
    Q_PROPERTY(double paperRatio READ paperRatio NOTIFY changed) // width to height
    Q_PROPERTY(bool canPrint READ canPrint NOTIFY changed)

public:
    // Everything on paper that belongs together: the full score or one part.
    struct Book {
        QString name; // of the part, or empty for the full score
        Layout layout;
        double staff; // height of a staff in millimetres
    };

    static constexpr double margin = 15; // millimetres

    // With `printToFile`, printing makes that file instead of paper, for tests.
    PrintScreen(Controller& app, const QString& folder, const QString& printToFile);

    QVariantList rows() const;
    int page() const { return m_page; }
    int pages() const { return int(m_pages.size()); }
    QString pageText() const;
    QString remark() const;
    double paperRatio() const;
    bool canPrint() const { return !m_printers.isEmpty(); }

    // The score as page view shows it: the pages of the full score on the chosen paper.
    Book scoreBook(const Score& score) const { return makeBook(score, {}, m_scoreStaff); }
    // What those pages depend on besides the score.
    struct Format {
        QSizeF paper; // millimetres
        double staff = 0;
        bool operator==(const Format&) const = default;
    };
    Format scoreFormat() const { return {paper().fullRect(QPageLayout::Millimeter).size(), m_scoreStaff}; }

    void begin(); // for the score that is open now
    void end();
    void paint(QPainter& painter, double width) const; // the preview's page

    Q_INVOKABLE void step(int row, int by);
    Q_INVOKABLE void turn(int by);
    Q_INVOKABLE void savePdf();
    Q_INVOKABLE void print();

Q_SIGNALS:
    void changed();

private:
    void refresh();
    Book makeBook(const Score& score, const QString& part, double staff) const;
    QPageLayout paper() const;
    void drawPage(QPainter& painter, const Book& book, int page, double unitsPerMm) const;
    bool drawBooks(QPagedPaintDevice& device, const std::vector<const Book*>& books, double unitsPerMm) const;
    QString writePdf(const QString& path, const std::vector<const Book*>& books) const;
    void saveParts(const QString& folder);
    double& staffSize();
    double staffSize() const { return const_cast<PrintScreen*>(this)->staffSize(); }
    void store(const char* name, const QVariant& value) const;

    Controller& m_app;
    QString m_file;
    QString m_printToFile;

    Score m_score;
    QStringList m_parts;
    std::vector<Id> m_partIds;
    int m_what = 0; // 0 the full score, then all parts, then each part
    bool m_letter = false;
    bool m_landscape = false;
    double m_scoreStaff = 6;
    double m_partStaff = 7;
    QStringList m_printers;
    int m_printer = 0;
    int m_copies = 1;

    std::vector<Book> m_books;
    std::vector<std::pair<int, int>> m_pages; // book and page in it
    int m_page = 0;
};

// Shows one page as it comes out of the printer.
class PagePreview : public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(toccata::PrintScreen* screen READ screen WRITE setScreen NOTIFY screenChanged)

public:
    explicit PagePreview(QQuickItem* parent = nullptr);
    PrintScreen* screen() const { return m_screen; }
    void setScreen(PrintScreen* screen);
    void paint(QPainter* painter) override;

Q_SIGNALS:
    void screenChanged();

private:
    PrintScreen* m_screen = nullptr;
};

} // namespace toccata
