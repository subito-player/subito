#include "appmodel.h"
#include "controlwindow.h"
#include "displays.h"

#include <QAbstractButton>
#include <QAbstractScrollArea>
#include <QApplication>
#include <QFile>
#include <QLayout>
#include <QPushButton>
#include <QScreen>
#include <QTemporaryDir>
#include <QTest>
#include <QTextDocument>
#include <QWindow>
#include <QtMath>
#include <functional>
#include <memory>

// The control window on a 150% Windows laptop panel: fit, elided texts, its picture buttons and the refit.
class TestWindow : public QObject
{
    Q_OBJECT

private slots:
    void pictureNameAndKeyNeverOverlap();
    void elidesExactlyWhenTheTextDoesNotFit();
    void fitsA150PercentLaptopScreen();
    void transportLabelsAreWholeAt1280();
    void onlyAMaximizedWindowThatCanFitIsMaximizedAgain();
    void refitsAtMostTwiceUntilTheWindowFits();
    void placeNeverUnminimizes();
    void screenAndScaleChangesMakeOneCheck();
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
    // The work area a fit check sees, how many checks ran and the refits they asked for.
    QRect available;
    int checks = 0;
    int refits = 0;
    QRect target;

    explicit Rig(Lang lang = Lang::hu)
    {
        settings = std::make_unique<Settings>(folder.path());
        model = std::make_unique<AppModel>(&player, settings.get(), [] { return 0.0; });
        model->setLang(lang);
        watcher = std::make_unique<DisplayWatcher>(nullptr, nullptr, Platform::OutputStyle{}, settings.get());
        window = std::make_unique<ControlWindow>(model.get(), watcher.get());
        crowd();
        window->resize(1280, 649);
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

    // Fit checks read `available` and only count refits; the window itself never moves.
    void hookFit()
    {
        window->setFitHooks(
            [this] {
                ++checks;
                return available;
            },
            [this](const QRect &client) {
                ++refits;
                target = client;
            });
    }

    // A scale change, then the 100 ms the check waits for more.
    void scaleChanged()
    {
        QEvent event(QEvent::DevicePixelRatioChange);
        QCoreApplication::sendEvent(window.get(), &event);
        QTest::qWait(250);
    }
};

// Counts the window's state changes: a restore to normal and back is two.
class StateChanges : public QObject
{
public:
    int count = 0;

protected:
    bool eventFilter(QObject *, QEvent *event) override
    {
        count += event->type() == QEvent::WindowStateChange;
        return false;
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

struct Elision
{
    int whole = 0;
    int elided = 0;
    QStringList wrong;
};

// Each visible ElidedLabel shows its whole text when that fits, else a text that fits and ends in "…".
Elision elision(QWidget *window)
{
    Elision result;
    for (QLabel *label : window->findChildren<QLabel *>()) {
        auto *elided = dynamic_cast<ElidedLabel *>(label);
        if (!elided || !elided->isVisible() || elided->fullText().isEmpty())
            continue;
        const bool rich = elided->textFormat() == Qt::RichText;
        const auto plain = [&](const QString &shown) {
            QTextDocument document;
            document.setHtml(shown);
            return rich ? document.toPlainText() : shown;
        };
        const auto width = [&](const QString &shown) {
            if (!rich)
                return elided->fontMetrics().horizontalAdvance(shown);
            QTextDocument document;
            document.setDefaultFont(elided->font());
            document.setDocumentMargin(0);
            document.setHtml(shown);
            return qCeil(document.idealWidth());
        };
        const int room = elided->contentsRect().width() - 2 * elided->margin();
        const bool fits = width(elided->fullText()) <= room;
        const bool right = fits ? elided->text() == elided->fullText()
                                : plain(elided->text()).endsWith(QChar(0x2026)) && width(elided->text()) <= room;
        ++(fits ? result.whole : result.elided);
        if (!right)
            result.wrong << QString("\"%1\" in %2 px shows \"%3\"")
                                .arg(plain(elided->fullText()).left(30))
                                .arg(room)
                                .arg(plain(elided->text()).left(30));
    }
    return result;
}
} // namespace

// Field report: "üres" and "Num 1" drawn over each other; with the real fonts in a real button they now sit apart.
void TestWindow::pictureNameAndKeyNeverOverlap()
{
    const QRect inner = QRect(0, 0, 90, 88).adjusted(6, 6, -6, -6);
    const QFontMetrics name(ControlLayout::pictureNameFont());
    const QFontMetrics key(ControlLayout::pictureKeyFont());
    for (const bool filled : {false, true}) {
        const ControlLayout::PictureLabels labels =
            ControlLayout::pictureLabels(inner, filled, name.height(), key.height());
        const QRect nameBox = name.boundingRect(labels.name, Qt::AlignCenter, "üres");
        const QRect keyBox = key.boundingRect(labels.key, Qt::AlignCenter, "Num 1");
        QVERIFY2(nameBox.bottom() < keyBox.top(), filled ? "filled" : "empty");
        QVERIFY(nameBox.top() >= inner.top() && keyBox.bottom() <= inner.bottom());
        // A filled button's thumbnail is 34 px tall.
        if (filled)
            QVERIFY(nameBox.top() >= inner.top() + 34);
    }
}

// One pixel short of the text's width is where "…" starts, for plain and for coloured rich text.
void TestWindow::elidesExactlyWhenTheTextDoesNotFit()
{
    const std::vector<std::pair<Qt::TextFormat, QString>> texts = {
        {Qt::PlainText, "HANG BE → Hangszórók (Realtek(R) Audio)"},
        {Qt::RichText,
         "<span style=\"color:#ff3b30\">●</span> <span style=\"color:#8b90a0\">Projektor: Samsung</span>"},
    };
    for (const auto &[format, full] : texts) {
        ElidedLabel label;
        label.setTextFormat(format);
        label.setFullText(full);
        label.show();
        const int natural = label.sizeHint().width();
        label.resize(natural, label.sizeHint().height());
        QCOMPARE(label.text(), full);
        label.resize(natural - 1, label.sizeHint().height());
        QTextDocument shown;
        shown.setHtml(label.text());
        const QString plain = format == Qt::RichText ? shown.toPlainText() : label.text();
        QVERIFY2(plain.endsWith(QChar(0x2026)), qPrintable(plain));
        if (format == Qt::RichText)
            QVERIFY2(label.text().contains("#8b90a0"), "the cut run keeps its colour");
        QCOMPARE(label.minimumSizeHint().width(), 0);
    }
}

// 150% on 1920x1080 under Windows 11's 48 px taskbar: 1280x649; 12 px is a guess at Segoe UI's taller lines,
// unmeasured.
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
            const Elision labels = elision(rig.window.get());
            QVERIFY2(labels.wrong.isEmpty(), qPrintable(mode + ": " + labels.wrong.join("; ")));
            QVERIFY2(labels.whole > 0 && labels.elided > 0, qPrintable(mode));
        });
    }
}

// "Lejátszás" read "Lejáts…" at 1280: a narrow key takes a smaller font before it cuts a word.
void TestWindow::transportLabelsAreWholeAt1280()
{
    for (const Lang lang : {Lang::hu, Lang::en}) {
        Rig rig(lang);
        int keys = 0;
        for (QAbstractButton *button : rig.window->findChildren<QAbstractButton *>()) {
            const QString label = button->accessibleName();
            if (qobject_cast<QPushButton *>(button) || label.isEmpty())
                continue;
            ++keys;
            QVERIFY2(button->text().isEmpty(), qPrintable(label + " is a button text, where & is a shortcut"));
            const int width = button->width() - 2 * ControlLayout::keyPadding;
            const ControlLayout::KeyLabel fitted = ControlLayout::keyLabel(label, label == "GO", width);
            QVERIFY2(fitted.text == label, qPrintable(QString("%1 in %2 px").arg(label).arg(width)));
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

// A refit that does not take is tried once more, then left; a check that finds the window fitting re-arms it.
void TestWindow::refitsAtMostTwiceUntilTheWindowFits()
{
    Rig rig;
    rig.window->showMaximized();
    rig.settle();
    rig.hookFit();
    const QRect beside(rig.window->geometry().right() + 1, 0, 1280, 649);
    rig.available = beside;
    for (int check = 1; check <= 4; ++check)
        rig.scaleChanged();
    QCOMPARE(rig.checks, 4);
    QCOMPARE(rig.refits, 2);
    // Offscreen frames are 2 px all round: no caption, so the client asked for is the whole work area.
    QCOMPARE(rig.target, beside);
    rig.available = rig.window->geometry().adjusted(0, 0, 400, 400);
    rig.scaleChanged();
    QCOMPARE(rig.refits, 2);
    rig.available = beside;
    rig.scaleChanged();
    QCOMPARE(rig.refits, 3);
    // The real refit only sets the rectangle (which offscreen ignores): never a restore to normal and back.
    StateChanges states;
    rig.window->installEventFilter(&states);
    rig.window->setFitHooks([beside] { return beside; }, {});
    rig.scaleChanged();
    QCOMPARE(states.count, 0);
    QVERIFY(rig.window->isMaximized());
    rig.window->removeEventFilter(&states);
}

// Win+D or the taskbar minimized it: a display change puts it back on its screen but leaves it minimized.
void TestWindow::placeNeverUnminimizes()
{
    Rig rig;
    rig.window->showMinimized();
    rig.settle();
    rig.window->place();
    rig.settle();
    QVERIFY(rig.window->isMinimized());
    rig.window->showNormal();
    rig.settle();
    rig.window->place();
    rig.settle();
    QVERIFY(rig.window->isMaximized());
}

// A screen change and a scale change arrive together when a window moves between displays: one check for both.
void TestWindow::screenAndScaleChangesMakeOneCheck()
{
    Rig rig;
    rig.window->showMaximized();
    rig.settle();
    QTest::qWait(250);
    rig.available = rig.window->geometry();
    rig.hookFit();
    emit rig.window->windowHandle()->screenChanged(rig.window->screen());
    QTest::qWait(250);
    QCOMPARE(rig.checks, 1);
    rig.scaleChanged();
    QCOMPARE(rig.checks, 2);
    QEvent scale(QEvent::DevicePixelRatioChange);
    QCoreApplication::sendEvent(rig.window.get(), &scale);
    emit rig.window->windowHandle()->screenChanged(rig.window->screen());
    QTest::qWait(250);
    QCOMPARE(rig.checks, 3);
    QCOMPARE(rig.refits, 0);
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
