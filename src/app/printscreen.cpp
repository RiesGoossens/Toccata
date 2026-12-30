#include "app/printscreen.h"

#include "app/controller.h"
#include "model/notation.h"
#include "render/painter.h"

#include <QDir>
#include <QFileInfo>
#include <QLocale>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QPrinter>
#include <QPrinterInfo>
#include <QSaveFile>
#include <QSettings>
#include <algorithm>

namespace toccata {
namespace {

constexpr double margin = 15; // millimetres
constexpr double smallestStaff = 3, largestStaff = 9, staffStep = 0.5;
constexpr int mostCopies = 99;

enum Row { What, Paper, Orientation, StaffSize, Printer, Copies };

} // namespace

PrintScreen::PrintScreen(Controller& app, const QString& folder, const QString& printToFile)
    : m_app(app), m_file(folder + QStringLiteral("/settings.ini")), m_printToFile(printToFile)
{
    const QSettings settings(m_file, QSettings::IniFormat);
    const auto staff = [&](const char* name, double usual) {
        const double size = settings.value(QLatin1String(name), usual).toDouble();
        return size >= smallestStaff && size <= largestStaff ? size : usual;
    };
    m_letter = settings.value(QStringLiteral("print/letter"), QLocale().measurementSystem() == QLocale::ImperialUSSystem).toBool();
    m_landscape = settings.value(QStringLiteral("print/landscape"), false).toBool();
    m_scoreStaff = staff("print/scoreStaff", m_scoreStaff);
    m_partStaff = staff("print/partStaff", m_partStaff);
}

void PrintScreen::store(const char* name, const QVariant& value) const
{
    QSettings(m_file, QSettings::IniFormat).setValue(QLatin1String(name), value);
}

double& PrintScreen::staffSize() { return m_what == 0 ? m_scoreStaff : m_partStaff; }

void PrintScreen::begin()
{
    m_score = m_app.editor().score();
    m_parts.clear();
    m_partIds.clear();
    for (const StaffPtr& staff : m_score.staves) {
        if (m_partIds.empty() || m_partIds.back() != staff->part) {
            m_partIds.push_back(staff->part);
            m_parts.append(QString::fromStdString(staff->instrument.name));
        }
    }
    m_what = 0;
    m_page = 0;
    m_copies = 1;
    // Asked each time, because printers come and go.
    m_printers = QPrinterInfo::availablePrinterNames();
    if (m_printers.isEmpty() && !m_printToFile.isEmpty())
        m_printers.append(QStringLiteral("Test printer"));
    const QString last = QSettings(m_file, QSettings::IniFormat).value(QStringLiteral("print/printer")).toString();
    const qsizetype index = m_printers.indexOf(m_printers.contains(last) ? last : QPrinterInfo::defaultPrinterName());
    m_printer = int(std::max<qsizetype>(0, index));
    refresh();
}

void PrintScreen::end()
{
    m_score = {};
    m_books.clear();
    m_pages.clear();
}

QPageLayout PrintScreen::paper() const
{
    return {QPageSize(m_letter ? QPageSize::Letter : QPageSize::A4), m_landscape ? QPageLayout::Landscape : QPageLayout::Portrait,
            QMarginsF(0, 0, 0, 0), QPageLayout::Millimeter};
}

double PrintScreen::paperRatio() const
{
    const QRectF size = paper().fullRect();
    return size.width() / size.height();
}

PrintScreen::Book PrintScreen::makeBook(const Score& score, const QString& part) const
{
    const QRectF size = paper().fullRect(QPageLayout::Millimeter);
    Book book{part, {}, staffSize()};
    // Smaller, if that is what it takes to get all instruments on the page.
    for (;; book.staff -= staffStep) {
        const double space = book.staff / 4;
        book.layout = layoutPages(score, {(size.width() - 2 * margin) / space, (size.height() - 2 * margin) / space,
                                          !part.isEmpty(), part.toStdString()});
        if (book.layout.fits || book.staff - staffStep < smallestStaff)
            return book;
    }
}

void PrintScreen::refresh()
{
    m_books.clear();
    if (m_what == 0)
        m_books.push_back(makeBook(m_score, {}));
    for (int part = 0; part < m_parts.size(); ++part) {
        if (m_what == 1 || m_what == part + 2)
            m_books.push_back(makeBook(partOf(m_score, m_partIds[size_t(part)]), m_parts[part]));
    }
    m_pages.clear();
    for (int book = 0; book < int(m_books.size()); ++book) {
        for (int page = 0; page < m_books[size_t(book)].layout.pages; ++page)
            m_pages.push_back({book, page});
    }
    m_page = std::clamp(m_page, 0, pages() - 1);
    Q_EMIT changed();
}

QVariantList PrintScreen::rows() const
{
    const auto row = [](const char* id, const QString& label, const QString& value) {
        return QVariantMap{{QStringLiteral("id"), QString::fromLatin1(id)}, {QStringLiteral("label"), label}, {QStringLiteral("value"), value}};
    };
    return {row("what", tr("What"), m_what == 0 ? tr("Full score") : m_what == 1 ? tr("All parts") : m_parts.value(m_what - 2)),
            row("paper", tr("Paper"), m_letter ? tr("Letter") : tr("A4")),
            row("orientation", tr("Orientation"), m_landscape ? tr("Landscape") : tr("Portrait")),
            row("staff", tr("Staff size"), tr("%1 mm").arg(QLocale().toString(staffSize()))),
            row("printer", tr("Printer"), m_printers.isEmpty() ? tr("None found") : m_printers[m_printer]),
            row("copies", tr("Copies"), QString::number(m_copies))};
}

QString PrintScreen::pageText() const
{
    if (m_pages.empty())
        return {};
    const QString text = tr("Page %1 of %2").arg(m_page + 1).arg(pages());
    const QString& part = m_books[size_t(m_pages[size_t(m_page)].first)].name;
    return m_what == 1 ? part + QStringLiteral(" \u2013 ") + text : text;
}

QString PrintScreen::remark() const
{
    const auto smallest = std::ranges::min_element(m_books, {}, &Book::staff);
    if (smallest == m_books.end())
        return {};
    if (!smallest->layout.fits)
        return tr("There are too many instruments for this paper, so the lowest fall off the page.");
    if (smallest->staff < staffSize())
        return tr("Printed at %1 mm, so that all instruments fit on the page.").arg(QLocale().toString(smallest->staff));
    return {};
}

void PrintScreen::step(int row, int by)
{
    m_app.notify({}); // what it said was about the choices before
    m_app.update();
    const auto around = [&](int value, qsizetype count) { return int((value + by % count + count) % count); };
    switch (row) {
    case What:
        m_what = around(m_what, m_parts.size() > 1 ? m_parts.size() + 2 : 1);
        m_page = 0;
        break;
    case Paper:
        m_letter = !m_letter;
        store("print/letter", m_letter);
        break;
    case Orientation:
        m_landscape = !m_landscape;
        store("print/landscape", m_landscape);
        break;
    case StaffSize:
        staffSize() = std::clamp(staffSize() + by * staffStep, smallestStaff, largestStaff);
        store(m_what == 0 ? "print/scoreStaff" : "print/partStaff", staffSize());
        break;
    case Printer:
        if (!m_printers.isEmpty()) {
            m_printer = around(m_printer, m_printers.size());
            store("print/printer", m_printers[m_printer]);
        }
        Q_EMIT changed();
        return;
    case Copies:
        m_copies = std::clamp(m_copies + by, 1, mostCopies);
        Q_EMIT changed();
        return;
    }
    refresh();
}

void PrintScreen::turn(int by)
{
    m_page = std::clamp(m_page + by, 0, std::max(0, pages() - 1));
    Q_EMIT changed();
}

void PrintScreen::drawPage(QPainter& painter, const Book& book, int page, double unitsPerMm) const
{
    painter.save();
    painter.scale(unitsPerMm, unitsPerMm);
    painter.translate(margin, margin);
    painter.scale(book.staff / 4, book.staff / 4);
    paintPage(painter, book.layout, page, PaintColors{}); // black, whatever the screen looks like
    painter.restore();
}

void PrintScreen::paint(QPainter& painter, double width) const
{
    if (m_pages.empty())
        return;
    const auto [book, page] = m_pages[size_t(m_page)];
    drawPage(painter, m_books[size_t(book)], page, width / paper().fullRect(QPageLayout::Millimeter).width());
}

bool PrintScreen::drawBooks(QPagedPaintDevice& device, const std::vector<const Book*>& books, double unitsPerMm) const
{
    QPainter painter;
    if (!painter.begin(&device))
        return false;
    bool isFirst = true;
    for (const Book* book : books) {
        for (int page = 0; page < book->layout.pages; ++page) {
            if (!isFirst && !device.newPage())
                return false;
            isFirst = false;
            drawPage(painter, *book, page, unitsPerMm);
        }
    }
    return painter.end();
}

QString PrintScreen::writePdf(const QString& path, const std::vector<const Book*>& books) const
{
    QSaveFile file(path);
    if (file.open(QIODevice::WriteOnly)) {
        bool drawn = false;
        {
            QPdfWriter pdf(&file);
            pdf.setResolution(1200);
            pdf.setPageLayout(paper());
            pdf.setTitle(QFileInfo(path).completeBaseName());
            pdf.setCreator(QStringLiteral("Toccata"));
            drawn = drawBooks(pdf, books, 1200 / 25.4);
        }
        if (drawn && file.commit())
            return {};
    }
    return tr("%1 could not be written: %2").arg(QDir::toNativeSeparators(path), file.errorString());
}

void PrintScreen::savePdf()
{
    if (m_what == 1) {
        m_app.pickFile({.saving = true, .folder = true, .suggestion = m_app.suggestedFile({}), .filter = {}, .suffix = {},
                        .then = [this](const QString& folder) { saveParts(folder); }});
        return;
    }
    const QString name = m_app.documentName() + (m_what == 0 ? QString() : QStringLiteral(" - ") + m_books[0].name);
    m_app.pickFile({.saving = true, .suggestion = m_app.suggestedFile(name + QStringLiteral(".pdf")), .filter = tr("PDF files (*.pdf)"),
                    .suffix = QStringLiteral("pdf"), .then = [this](const QString& path) {
        const QString error = writePdf(path, {&m_books[0]});
        m_app.notify(error.isEmpty() ? tr("Saved %1.").arg(QFileInfo(path).fileName()) : error, !error.isEmpty());
    }});
}

void PrintScreen::saveParts(const QString& folder)
{
    QStringList paths;
    int existing = 0;
    for (const Book& book : m_books) {
        const QString name = Documents::fileName(m_app.documentName() + QStringLiteral(" - ") + book.name);
        QString path = QDir(folder).filePath(name + QStringLiteral(".pdf"));
        // Two parts can have the same name.
        for (int n = 2; paths.contains(path, Qt::CaseInsensitive); ++n)
            path = QDir(folder).filePath(QStringLiteral("%1 (%2).pdf").arg(name).arg(n));
        existing += QFileInfo::exists(path);
        paths.append(path);
    }
    const auto write = [this, paths, folder] {
        for (qsizetype i = 0; i < paths.size(); ++i) {
            if (const QString error = writePdf(paths[i], {&m_books[size_t(i)]}); !error.isEmpty()) {
                m_app.notify(error, true);
                return;
            }
        }
        m_app.notify(tr("Saved %1 parts in %2.").arg(paths.size()).arg(QDir::toNativeSeparators(folder)));
    };
    if (existing == 0) {
        write();
        return;
    }
    m_app.ask({existing == 1 ? tr("One of these files is already there. Replace it?")
                             : tr("%1 of these files are already there. Replace them?").arg(existing),
               {{QStringLiteral("R"), tr("Replace"), write}, {QStringLiteral("Esc"), tr("Cancel"), {}}}});
}

void PrintScreen::print()
{
    if (m_printers.isEmpty()) {
        m_app.notify(tr("No printer was found. You can save a PDF file instead."), true);
        m_app.update();
        return;
    }
    QPrinter printer(QPrinter::HighResolution);
    printer.setPrinterName(m_printers[m_printer]);
    if (!m_printToFile.isEmpty()) {
        const bool isReal = printer.isValid();
        printer.setOutputFileName(m_printToFile);
        printer.setOutputFormat(isReal ? QPrinter::NativeFormat : QPrinter::PdfFormat);
    }
    // The whole sheet counts, not the part that this printer can reach; our margins are wide enough.
    printer.setFullPage(true);
    printer.setPageLayout(paper());
    printer.setFullPage(true);
    printer.setCopyCount(m_copies);
    printer.setCollateCopies(true);
    printer.setDocName(m_app.documentName());
    std::vector<const Book*> books;
    for (const Book& book : m_books)
        books.push_back(&book);
    if (drawBooks(printer, books, printer.logicalDpiX() / 25.4))
        m_app.notify(tr("Sent to %1.").arg(m_printers[m_printer]));
    else
        m_app.notify(tr("%1 did not accept the pages. Check the printer and try again.").arg(m_printers[m_printer]), true);
    m_app.update();
}

PagePreview::PagePreview(QQuickItem* parent) : QQuickPaintedItem(parent)
{
    setFillColor(Qt::white);
}

void PagePreview::setScreen(PrintScreen* screen)
{
    m_screen = screen;
    connect(screen, &PrintScreen::changed, this, [this] { update(); });
    Q_EMIT screenChanged();
}

void PagePreview::paint(QPainter* painter)
{
    if (m_screen)
        m_screen->paint(*painter, width());
}

} // namespace toccata
