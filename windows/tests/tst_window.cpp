#include "appmodel.h"
#include "controlwindow.h"
#include "displays.h"

#include <QAbstractButton>
#include <QAbstractScrollArea>
#include <QApplication>
#include <QFile>
#include <QImage>
#include <QLabel>
#include <QLayout>
#include <QPainter>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTest>
#include <QTextDocument>
#include <QtMath>
#include <functional>
#include <memory>

// The control window on the screens of a Windows laptop: 150% scaling, a larger system font, its picture buttons.
class TestWindow : public QObject
{
    Q_OBJECT

private slots:
    void pictureNameAndKeyNeverOverlap();
    void fitsA150PercentLaptopScreen();
    void fitsWithAOneAndAHalfTimesSystemFont();
    void transportLabelsAreWholeAt1280();
    void onlyAMaximizedWindowThatCanFitIsMaximizedAgain();
};

namespace {
class FakePlayer : public Player
{
public:
    void apply(const Effects &) override {}
    void setPictures(const std::vector<std::optional<LogoFile>> &files) override { pictures = files; }
    bool showable(int number) const override
    {
        return number >= 1 && number <= int(pictures.size()) && pictures[number - 1];
    }
    std::optional<PlayTime> time(Slot) const override { return std::nullopt; }
    QString file(Slot) const override { return {}; }
    void setDefaultBreakTitle(const QString &) override {}

    std::vector<std::optional<LogoFile>> pictures;
};

// A shown control window (offscreen) whose every text is as long as a real show, device and display make it.
struct Rig
{
    QTemporaryDir folder;
    FakePlayer player;
    std::unique_ptr<Settings> settings;
    std::unique_ptr<AppModel> model;
    std::unique_ptr<DisplayWatcher> watcher;
    std::unique_ptr<ControlWindow> window;

    explicit Rig(Lang lang = Lang::hu)
    {
        settings = std::make_unique<Settings>(folder.path());
        model = std::make_unique<AppModel>(&player, settings.get(), [] { return 0.0; });
        model->setLang(lang);
        watcher = std::make_unique<DisplayWatcher>(nullptr, nullptr, Platform::OutputStyle{}, settings.get());
        window = std::make_unique<ControlWindow>(model.get(), watcher.get());
        crowd();
        window->resize(1280, 720);
        window->show();
        settle();
    }

    void crowd()
    {
        const QString name = QString("Nagyon hosszú nevű filmzene és még hosszabb alcím ").repeated(3).trimmed();
        QFile movie(folder.filePath("show.movie.json"));
        if (movie.open(QIODevice::WriteOnly))
            movie.write(QString(R"({"format": 1, "title": "%1", "items": [{"type": "clip", "file": "01_%1.mp4",
                "brief": "%1"}, {"type": "clip", "file": "02_%1.mp4", "brief": "%1"}]})")
                            .arg(name)
                            .toUtf8());
        movie.close();
        model->open(folder.filePath("show.movie.json"));
        model->setAudioDevice("Hangszórók (Realtek(R) High Definition Audio, a laptop saját hangszórója)");
        const QString display = "Samsung S24F350 Ultra Wide Professional Curved Monitor";
        model->outputChanged({true, display, 59.94, false},
                             {{1, display, "a", false},
                              {2, "DELL P2723D Professional Monitor With A Long Name", "b", false},
                              {3, "LG Electronics HDR 4K Projector Edition", "c", false}},
                             1);
        model->loadFailed(folder.filePath("01_" + name + ".mp4"), LoadFailure::CannotLoad);
        model->loadFailed(folder.filePath("02_" + name + ".mp4"), LoadFailure::CannotLoad);
        model->armIndex(1);
    }

    void settle()
    {
        QApplication::processEvents();
        window->layout()->activate();
        QApplication::processEvents();
    }

    QSize minimum()
    {
        settle();
        return window->minimumSizeHint().expandedTo(window->minimumSize());
    }

    // Each mode the operator meets: rehearsal, editing, concert.
    void eachMode(const std::function<void(const QString &)> &check)
    {
        check("rehearsal");
        model->editor().toggleEditing();
        settle();
        check("editing");
        model->editor().toggleEditing();
        model->restoreMode(Mode::concert);
        settle();
        check("concert");
    }
};

QString text(const QSize &size)
{
    return QString("%1x%2").arg(size.width()).arg(size.height());
}

// Visible widgets outside the window's rectangle, but for those a scroll area clips on purpose.
QStringList cut(QWidget *window)
{
    QStringList found;
    for (QWidget *child : window->findChildren<QWidget *>()) {
        bool scrolled = false;
        for (QWidget *up = child->parentWidget(); up && up != window; up = up->parentWidget())
            scrolled = scrolled || qobject_cast<QAbstractScrollArea *>(up);
        const QRect place(child->mapTo(window, QPoint(0, 0)), child->size());
        if (child->isVisible() && !scrolled && !place.isEmpty() && !window->rect().contains(place))
            found << QString("%1 at %2,%3 %4")
                         .arg(child->metaObject()->className())
                         .arg(place.x())
                         .arg(place.y())
                         .arg(text(place.size()));
    }
    return found;
}

// Visible one-line labels whose text is wider than the label: cut off instead of ending in "…".
QStringList clipped(QWidget *window)
{
    QStringList found;
    for (QLabel *label : window->findChildren<QLabel *>()) {
        if (!label->isVisible() || label->wordWrap() || label->text().isEmpty())
            continue;
        int width = label->fontMetrics().horizontalAdvance(label->text());
        if (label->textFormat() == Qt::RichText) {
            QTextDocument document;
            document.setDefaultFont(label->font());
            document.setDocumentMargin(0);
            document.setHtml(label->text());
            width = qCeil(document.idealWidth());
        }
        if (width > label->contentsRect().width())
            found
                << QString("\"%1\" %2 in %3").arg(label->text().left(40)).arg(width).arg(label->contentsRect().width());
    }
    return found;
}
} // namespace

// Field report: "üres" and "Num 1" drawn over each other; at every Windows scale they now sit apart.
void TestWindow::pictureNameAndKeyNeverOverlap()
{
    for (const double scale : {1.0, 1.25, 1.5}) {
        for (const int width : {60, 90, 160}) {
            QImage image(QSize(width, 88) * scale, QImage::Format_ARGB32);
            image.setDevicePixelRatio(scale);
            QPainter painter(&image);
            const QRect inner = QRect(0, 0, width, 88).adjusted(6, 6, -6, -6);
            painter.setFont(ControlLayout::pictureKeyFont());
            const int keyHeight = painter.fontMetrics().height();
            painter.setFont(ControlLayout::pictureNameFont());
            const int nameHeight = painter.fontMetrics().height();
            for (const bool filled : {false, true}) {
                const ControlLayout::PictureLabels labels =
                    ControlLayout::pictureLabels(inner, filled, nameHeight, keyHeight);
                painter.setFont(ControlLayout::pictureNameFont());
                const QRect name = painter.boundingRect(labels.name, Qt::AlignCenter, "üres");
                painter.setFont(ControlLayout::pictureKeyFont());
                const QRect key = painter.boundingRect(labels.key, Qt::AlignCenter, "Num 1");
                const QString at = QString("%1x, %2 px, %3").arg(scale).arg(width).arg(filled ? "filled" : "empty");
                QVERIFY2(name.bottom() < key.top(), qPrintable(at));
                QVERIFY2(name.top() >= inner.top() && key.bottom() <= inner.bottom(), qPrintable(at));
                // A filled button's thumbnail is 34 px tall.
                if (filled)
                    QVERIFY2(name.top() >= inner.top() + 34, qPrintable(at));
            }
        }
    }
}

// 150% on 1920x1080 under Windows 11's 48 px taskbar: 1280x649 maximized, less 12 px for Segoe UI's taller lines.
void TestWindow::fitsA150PercentLaptopScreen()
{
    const int segoe = 12;
    for (const Lang lang : {Lang::hu, Lang::en}) {
        Rig rig(lang);
        rig.eachMode([&](const QString &mode) {
            const QSize minimum = rig.minimum();
            QVERIFY2(minimum.width() <= 1280 && minimum.height() <= 649 - segoe,
                     qPrintable(mode + " " + text(minimum)));
            rig.window->resize(1280, 649);
            rig.settle();
            QVERIFY2(cut(rig.window.get()).isEmpty(), qPrintable(mode + ": " + cut(rig.window.get()).join("; ")));
            const QStringList texts = clipped(rig.window.get());
            QVERIFY2(texts.isEmpty(), qPrintable(mode + ": " + texts.join("; ")));
        });
    }
}

// The tester's laptop: 100% scaling, Windows' text size at 150% (1920x1040 above the taskbar).
void TestWindow::fitsWithAOneAndAHalfTimesSystemFont()
{
    const QFont normal = QApplication::font();
    QFont large = normal;
    large.setPointSizeF(normal.pointSizeF() * 1.5);
    QApplication::setFont(large);
    {
        Rig rig;
        rig.eachMode([&](const QString &mode) {
            const QSize minimum = rig.minimum();
            QVERIFY2(minimum.width() <= 1920 && minimum.height() <= 1040, qPrintable(mode + " " + text(minimum)));
        });
    }
    QApplication::setFont(normal);
}

// "Lejátszás" read "Lejáts…" at 1280: a narrow key takes a smaller font before it cuts a word.
void TestWindow::transportLabelsAreWholeAt1280()
{
    for (const Lang lang : {Lang::hu, Lang::en}) {
        Rig rig(lang);
        rig.window->resize(1280, 720);
        rig.settle();
        int keys = 0;
        for (QAbstractButton *button : rig.window->findChildren<QAbstractButton *>()) {
            if (qobject_cast<QPushButton *>(button) || button->text().isEmpty())
                continue;
            ++keys;
            const int width = button->width() - 2 * ControlLayout::keyPadding;
            const ControlLayout::KeyLabel label =
                ControlLayout::keyLabel(button->text(), button->text() == "GO", width);
            QVERIFY2(label.text == button->text(), qPrintable(QString("%1 in %2 px").arg(button->text()).arg(width)));
        }
        QCOMPARE(keys, 9);
    }
}

// Field log: "Unable to set geometry 1947x1046" on a 1920 screen. Maximized again only when that can help.
void TestWindow::onlyAMaximizedWindowThatCanFitIsMaximizedAgain()
{
    const QRect laptop(0, 0, 1920, 1040);
    const QSize minimum(1100, 690);
    const Qt::WindowStates maximized = Qt::WindowMaximized;
    QVERIFY(ControlWindow::overflows(maximized, QRect(0, 35, 1947, 1046), laptop, minimum));
    QVERIFY(!ControlWindow::overflows(maximized, QRect(0, 35, 1947, 1046), laptop, QSize(1947, 690)));
    QVERIFY(!ControlWindow::overflows(maximized, QRect(0, 23, 1920, 1017), laptop, minimum));
    QVERIFY(!ControlWindow::overflows(maximized, QRect(0, 23, 1921, 1017), laptop, minimum));
    QVERIFY(!ControlWindow::overflows(Qt::WindowNoState, QRect(0, 35, 1947, 1046), laptop, minimum));
    QVERIFY(!ControlWindow::overflows(Qt::WindowMinimized | Qt::WindowMaximized, QRect(-32000, -32000, 160, 28), laptop,
                                      minimum));
    QVERIFY(!ControlWindow::overflows(Qt::WindowFullScreen | Qt::WindowMaximized, QRect(0, 0, 1920, 1080), laptop,
                                      minimum));
    const QRect projector(1920, 0, 1920, 1040);
    QVERIFY(!ControlWindow::overflows(maximized, QRect(1920, 23, 1920, 1017), projector, minimum));
    QVERIFY(ControlWindow::overflows(maximized, QRect(0, 23, 1920, 1017), projector, minimum));
}

int main(int argc, char *argv[])
{
    // Real widgets, never a window on this Mac's screen, whoever starts the test.
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    TestWindow test;
    QTEST_SET_MAIN_SOURCE_PATH
    return QTest::qExec(&test, argc, argv);
}

#include "tst_window.moc"
