#include "engine/engine.h"
#include "engine/renderhub.h"
#include "engine/restartmatcher.h"

#include <QElapsedTimer>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <QPainter>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <algorithm>
#include <clocale>
#include <cmath>
#include <memory>

namespace {
const QString samples = SUBITO_SAMPLES;
// Players render and the compositor draws at this size; small, so a readback per frame stays cheap.
const QSize size(320, 180);
// Mean channel difference between frames of two different clips is far above this.
constexpr double otherPicture = 12;

QString clip(const char *name)
{
    return samples + "/clips/" + name;
}

QString logo(const char *name)
{
    return samples + "/logos/" + name;
}

// Mean absolute channel difference over a grid, 0 to 255.
double difference(const QImage &a, const QImage &b)
{
    double total = 0;
    int count = 0;
    for (int y = 0; y < a.height(); y += 4) {
        for (int x = 0; x < a.width(); x += 4) {
            const QRgb p = a.pixel(x, y);
            const QRgb q = b.pixel(x, y);
            total += std::abs(qRed(p) - qRed(q)) + std::abs(qGreen(p) - qGreen(q)) + std::abs(qBlue(p) - qBlue(q));
            count += 3;
        }
    }
    return total / count;
}

// Sample points where a channel differs by more than 40: the timecode alone changes dozens between two frames.
int changed(const QImage &a, const QImage &b)
{
    int count = 0;
    for (int y = 0; y < a.height(); y += 2) {
        for (int x = 0; x < a.width(); x += 2) {
            const QRgb p = a.pixel(x, y);
            const QRgb q = b.pixel(x, y);
            const int most =
                std::max({std::abs(qRed(p) - qRed(q)), std::abs(qGreen(p) - qGreen(q)), std::abs(qBlue(p) - qBlue(q))});
            count += most > 40;
        }
    }
    return count;
}

bool same(const QImage &a, const QImage &b)
{
    return changed(a, b) <= 2;
}

bool differs(const QImage &a, const QImage &b)
{
    return changed(a, b) >= 10;
}

bool isBlack(const QImage &image)
{
    int brightest = 0;
    for (int y = 0; y < image.height(); y += 4) {
        for (int x = 0; x < image.width(); x += 4) {
            const QRgb p = image.pixel(x, y);
            brightest = std::max({brightest, qRed(p), qGreen(p), qBlue(p)});
        }
    }
    return brightest < 24;
}

QRgb at(const QImage &image, double x, double y)
{
    return image.pixel(static_cast<int>(x * (image.width() - 1)), static_cast<int>(y * (image.height() - 1)));
}

double distance(QRgb p, QRgb q)
{
    return std::abs(qRed(p) - qRed(q)) + std::abs(qGreen(p) - qGreen(q)) + std::abs(qBlue(p) - qBlue(q));
}
} // namespace

class TestEngine : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();
    void init();
    void cleanup();
    void restartMatchesItsLoadInEitherOrder();
    void restartOfTheOldFileNeverReadiesTheNewOne();
    void restartMatchesItsSeekInEitherOrder();
    void staleRestartNeverLandsANewerSeek();
    void loadThatCannotBeSentReportsFailure();
    void loadReportsReadyWithAPicture();
    void goNeverShowsBlackOrTheOldClip();
    void blackCoverCutsInOneFrame();
    void logoFadesInAndAGoCutsTheFade();
    void endOfFileHoldsTheLastFrameAndReportsEnded();
    void parkedClipIsReadyOnlyAfterItsSeekLanded();
    void loopRestartsAtItsFirstFrame();
    void reshownLoopNeverShowsItsOldFrame();
    void picturesAndClipsAreUpright();
    void breakScreenShowsItsTextAndDropsTheCountdownAtZero();
    void missingClipFailsWithoutReachingMpv();

private:
    QImage composed();
    QImage frameOf(const MpvPlayer *player);
    bool loadReady(Slot slot, const QString &file, double at = 0);
    void showPlaying(Slot slot);

    std::unique_ptr<RenderHub> m_hub;
    // Frames are read back in a context of their own, as the output window draws, so fences and sharing count.
    QOffscreenSurface m_surface;
    QOpenGLContext m_consumer;
    std::unique_ptr<QOpenGLFramebufferObject> m_target;
    std::unique_ptr<Engine> m_engine;
};

void TestEngine::initTestCase()
{
    QVERIFY2(QFileInfo::exists(clip("02_smpte.mp4")), "no test clips: run make samples");
    m_hub = std::make_unique<RenderHub>();
    QString error;
    QVERIFY2(m_hub->start(&error), qPrintable(error));
    qInfo("GL: %s", qPrintable(m_hub->glInfo()));
    m_hub->setRenderSize(size);
    m_consumer.setShareContext(QOpenGLContext::globalShareContext());
    QVERIFY(m_consumer.create());
    QVERIFY(QOpenGLContext::areSharing(&m_consumer, QOpenGLContext::globalShareContext()));
    m_surface.setFormat(m_consumer.format());
    m_surface.create();
    QVERIFY(m_consumer.makeCurrent(&m_surface));
    m_target = std::make_unique<QOpenGLFramebufferObject>(size);
}

void TestEngine::cleanupTestCase()
{
    m_consumer.makeCurrent(&m_surface);
    m_target.reset();
    m_consumer.doneCurrent();
    m_hub.reset();
}

void TestEngine::init()
{
    // No sound device is ever opened by a test.
    m_engine = std::make_unique<Engine>(m_hub.get(), MpvOptions{{"ao", "null"}}, QString());
    QString error;
    QVERIFY2(m_engine->start(&error), qPrintable(error));
}

void TestEngine::cleanup()
{
    m_engine.reset();
}

// What the output window would show at this moment.
QImage TestEngine::composed()
{
    m_consumer.makeCurrent(&m_surface);
    m_target->bind();
    m_engine->compositor()->paint(size);
    m_target->release();
    return m_target->toImage();
}

QImage TestEngine::frameOf(const MpvPlayer *player)
{
    m_consumer.makeCurrent(&m_surface);
    m_target->bind();
    m_engine->compositor()->paintLayer(Compositor::Layer{Compositor::Layer::Player, player, {}}, size);
    m_target->release();
    return m_target->toImage();
}

bool TestEngine::loadReady(Slot slot, const QString &file, double at)
{
    QSignalSpy ready(m_engine.get(), &Engine::armedReady);
    m_engine->load(slot, file, at);
    if (!ready.wait(5000) || ready.size() != 1)
        return false;
    return ready.at(0).at(0).value<Slot>() == slot && ready.at(0).at(1).toString() == file;
}

void TestEngine::showPlaying(Slot slot)
{
    m_engine->show(Base::clip(slot));
    m_engine->play(slot);
}

void TestEngine::restartMatchesItsLoadInEitherOrder()
{
    RestartMatcher replyFirst;
    const quint64 first = replyFirst.load();
    QVERIFY(!replyFirst.replied(first, true, 7).ready);
    replyFirst.started(7);
    QVERIFY(replyFirst.restarted().ready);

    RestartMatcher restartFirst;
    const quint64 second = restartFirst.load();
    restartFirst.started(7);
    QVERIFY(!restartFirst.restarted().ready);
    QVERIFY(restartFirst.replied(second, true, 7).ready);
    QVERIFY(restartFirst.ready());
}

void TestEngine::restartOfTheOldFileNeverReadiesTheNewOne()
{
    RestartMatcher matcher;
    matcher.replied(matcher.load(), true, 1);
    matcher.started(1);
    QVERIFY(matcher.restarted().ready);
    const quint64 next = matcher.load();
    QVERIFY(!matcher.restarted().ready);
    QVERIFY(!matcher.replied(next, true, 2).ready);
    matcher.started(2);
    QVERIFY(matcher.restarted().ready);
}

void TestEngine::restartMatchesItsSeekInEitherOrder()
{
    RestartMatcher matcher;
    matcher.replied(matcher.load(), true, 1);
    matcher.started(1);
    matcher.restarted();
    const quint64 replyFirst = matcher.seek();
    QCOMPARE(matcher.replied(replyFirst, true, -1).seek, quint64(0));
    QCOMPARE(matcher.restarted().seek, replyFirst);
    const quint64 restartFirst = matcher.seek();
    QCOMPARE(matcher.restarted().seek, quint64(0));
    QCOMPARE(matcher.replied(restartFirst, true, -1).seek, restartFirst);
    QCOMPARE(matcher.restarted().seek, quint64(0));
}

// With an older seek still in flight, a restart before the newer one's reply may be the older one's.
void TestEngine::staleRestartNeverLandsANewerSeek()
{
    RestartMatcher matcher;
    matcher.replied(matcher.load(), true, 1);
    matcher.started(1);
    matcher.restarted();
    const quint64 older = matcher.seek();
    const quint64 newer = matcher.seek();
    QCOMPARE(matcher.replied(older, true, -1).seek, quint64(0));
    QCOMPARE(matcher.restarted().seek, quint64(0));
    QCOMPARE(matcher.replied(newer, true, -1).seek, quint64(0));
    QCOMPARE(matcher.restarted().seek, newer);
    const quint64 refused = matcher.seek();
    QCOMPARE(matcher.replied(refused, false, -1).seek, quint64(0));
    QCOMPARE(matcher.restarted().seek, quint64(0));
}

// NEXT shows the failure and GO refuses, instead of waiting for a ready that never comes.
void TestEngine::loadThatCannotBeSentReportsFailure()
{
    MpvPlayer unstarted("X", false);
    QSignalSpy failed(&unstarted, &MpvPlayer::failed);
    unstarted.load(clip("02_smpte.mp4"), 0);
    QCOMPARE(failed.size(), 1);
    QVERIFY(!unstarted.isReady());
}

void TestEngine::loadReportsReadyWithAPicture()
{
    QSignalSpy ready(m_engine.get(), &Engine::armedReady);
    m_engine->load(Slot::a, clip("02_smpte.mp4"), 0);
    QVERIFY(!m_engine->isReady(Slot::a));
    QVERIFY(ready.wait(5000));
    QCOMPARE(ready.size(), 1);
    QCOMPARE(ready.at(0).at(0).value<Slot>(), Slot::a);
    QCOMPARE(ready.at(0).at(1).toString(), clip("02_smpte.mp4"));
    QVERIFY(std::abs(ready.at(0).at(2).toDouble() - 30) < 0.5);
    QVERIFY(m_engine->isReady(Slot::a));
    QVERIFY(!isBlack(frameOf(m_engine->player(Slot::a))));
    QVERIFY(isBlack(composed()));
    m_engine->show(Base::clip(Slot::a));
    QVERIFY(!isBlack(composed()));
}

void TestEngine::goNeverShowsBlackOrTheOldClip()
{
    QVERIFY(loadReady(Slot::a, clip("02_smpte.mp4")));
    showPlaying(Slot::a);
    QVERIFY(loadReady(Slot::b, clip("03_other_source.mp4")));
    QTest::qWait(300);
    struct Step
    {
        Slot from;
        Slot to;
        const char *next;
    };
    // The second GO swaps back into the player that held the first clip.
    for (const Step &step : {Step{Slot::a, Slot::b, "04_four_by_three.mp4"}, Step{Slot::b, Slot::a, ""}}) {
        const QImage before = composed();
        QVERIFY(!isBlack(before));
        m_engine->apply({Effect::show(Base::clip(step.to)), Effect::play(step.to), Effect::pause(step.from)});
        QSignalSpy ready(m_engine.get(), &Engine::armedReady);
        if (*step.next)
            m_engine->load(step.from, clip(step.next), 0);
        QElapsedTimer clock;
        clock.start();
        int frames = 0;
        while (clock.elapsed() < 1200) {
            const QImage now = composed();
            QVERIFY2(!isBlack(now), qPrintable(QString("black frame %1 ms after GO").arg(clock.elapsed())));
            const double change = difference(now, before);
            QVERIFY2(change > otherPicture,
                     qPrintable(QString("old clip %1 ms after GO (difference %2)").arg(clock.elapsed()).arg(change)));
            ++frames;
            QTest::qWait(8);
        }
        QVERIFY(frames > 40);
        if (*step.next)
            QVERIFY(!ready.isEmpty() || ready.wait(5000));
    }
}

void TestEngine::blackCoverCutsInOneFrame()
{
    QVERIFY(loadReady(Slot::a, clip("02_smpte.mp4")));
    showPlaying(Slot::a);
    QTest::qWait(200);
    QVERIFY(!isBlack(composed()));
    m_engine->setCover(Cover::black());
    QVERIFY(isBlack(composed()));
    const double before = m_engine->player(Slot::a)->position();
    QTest::qWait(500);
    QVERIFY(isBlack(composed()));
    // Covered, the clip runs on in step with the music.
    QVERIFY(m_engine->player(Slot::a)->position() > before + 0.2);
    m_engine->setCover(std::nullopt);
    QVERIFY(!isBlack(composed()));
}

void TestEngine::logoFadesInAndAGoCutsTheFade()
{
    m_engine->setPictures({LogoFile{LogoFile::Kind::image, logo("sponsor.png")}});
    QVERIFY(m_engine->showable(1));
    QVERIFY(!m_engine->showable(2));
    QVERIFY(loadReady(Slot::a, clip("02_smpte.mp4")));
    showPlaying(Slot::a);
    QVERIFY(loadReady(Slot::b, clip("03_other_source.mp4")));
    // The sponsor card's background, over the bars' grey at the same spot.
    const QRgb card = qRgb(0x1b, 0x2a, 0x4a);
    QVERIFY(distance(at(composed(), 0.05, 0.1), card) > 100);

    m_engine->setCover(Cover::logo(1));
    QElapsedTimer clock;
    clock.start();
    double alpha = -1;
    double gap = 1e9;
    qint64 full = -1;
    while (clock.elapsed() < 700) {
        const qint64 time = clock.elapsed();
        const double now = m_engine->compositor()->coverAlpha();
        const double away = distance(at(composed(), 0.05, 0.1), card);
        QVERIFY2(now >= alpha, qPrintable(QString("alpha fell from %1 to %2 at %3 ms").arg(alpha).arg(now).arg(time)));
        QVERIFY2(away <= gap + 4, qPrintable(QString("picture moved away from the card at %1 ms").arg(time)));
        if (alpha < 0)
            QVERIFY2(now < 0.15, qPrintable(QString("fade started at alpha %1").arg(now)));
        if (now >= 1 && full < 0)
            full = time;
        alpha = now;
        gap = std::min(gap, away);
        QTest::qWait(10);
    }
    QVERIFY2(full >= 450 && full <= 650, qPrintable(QString("alpha reached 1 after %1 ms").arg(full)));
    QVERIFY(gap < 8);

    // Out again, and a GO halfway through the fade-in cuts: the new clip alone, at once.
    m_engine->setCover(std::nullopt);
    QTest::qWait(600);
    m_engine->setCover(Cover::logo(1));
    QTest::qWait(200);
    QVERIFY(m_engine->compositor()->fading());
    m_engine->apply({Effect::show(Base::clip(Slot::b)), Effect::setCover(std::nullopt), Effect::play(Slot::b),
                     Effect::pause(Slot::a)});
    QCOMPARE(m_engine->compositor()->coverAlpha(), 1.0);
    QVERIFY(!m_engine->compositor()->fading());
    for (int i = 0; i < 20; ++i) {
        QVERIFY(same(composed(), frameOf(m_engine->player(Slot::b))));
        QTest::qWait(10);
    }
}

void TestEngine::endOfFileHoldsTheLastFrameAndReportsEnded()
{
    // The loop logo has no fade to black at its end, so its last frame is a picture.
    QVERIFY(loadReady(Slot::a, logo("event_loop.mp4"), 3.2));
    QSignalSpy ended(m_engine.get(), &Engine::liveEnded);
    showPlaying(Slot::a);
    QVERIFY(ended.wait(4000));
    QCOMPARE(ended.size(), 1);
    QCOMPARE(ended.at(0).at(0).value<Slot>(), Slot::a);
    QVERIFY(m_engine->player(Slot::a)->atEnd());
    QTest::qWait(100);
    const QImage last = composed();
    QVERIFY(!isBlack(last));
    QTest::qWait(500);
    QVERIFY(same(composed(), last));
    QCOMPARE(ended.size(), 1);
    // keep-open kept the file: Home after the end still finds its frames.
    m_engine->seekTo(Slot::a, 2);
    QTRY_VERIFY_WITH_TIMEOUT(differs(composed(), last), 3000);
    QTRY_VERIFY(!m_engine->player(Slot::a)->atEnd());
}

void TestEngine::parkedClipIsReadyOnlyAfterItsSeekLanded()
{
    QVERIFY(loadReady(Slot::a, clip("01_letterboxed.mp4")));
    const QImage start = frameOf(m_engine->player(Slot::a));
    QImage parked;
    QSignalSpy ready(m_engine.get(), &Engine::armedReady);
    const QMetaObject::Connection grab =
        connect(m_engine.get(), &Engine::armedReady, this, [&] { parked = frameOf(m_engine->player(Slot::a)); });
    m_engine->seekTo(Slot::a, 12);
    QVERIFY(ready.isEmpty());
    QVERIFY(ready.wait(3000));
    disconnect(grab);
    QTest::qWait(300);
    QCOMPARE(ready.size(), 1);
    QCOMPARE(ready.at(0).at(0).value<Slot>(), Slot::a);
    QVERIFY(std::abs(m_engine->player(Slot::a)->position() - 12) < 0.05);
    QVERIFY2(differs(parked, start), "ready came with the old frame");

    // The same frame as a fresh load at 12 s, and GO shows it first.
    QVERIFY(loadReady(Slot::b, clip("01_letterboxed.mp4"), 12));
    QVERIFY(same(frameOf(m_engine->player(Slot::b)), parked));
    m_engine->apply({Effect::show(Base::clip(Slot::a)), Effect::play(Slot::a)});
    QVERIFY(same(composed(), parked));
}

void TestEngine::loopRestartsAtItsFirstFrame()
{
    const QString path = logo("event_loop.mp4");
    m_engine->setPictures({std::nullopt, LogoFile{LogoFile::Kind::loop, path}});
    const MpvPlayer *loop = m_engine->loopPlayer(path);
    QVERIFY(loop);
    QTRY_VERIFY_WITH_TIMEOUT(loop->isReady(), 5000);
    QVERIFY(m_engine->showable(2));
    const QImage first = frameOf(loop);
    QVERIFY(!isBlack(first));
    // Paused on its first frame until shown.
    QTest::qWait(400);
    QVERIFY(same(frameOf(loop), first));

    m_engine->setCover(Cover::logo(2));
    QTest::qWait(1000);
    QVERIFY(differs(frameOf(loop), first));
    QSignalSpy rewound(loop, &MpvPlayer::seekLanded);
    m_engine->setCover(std::nullopt);
    // Still running while it fades out, rewound only after.
    QTest::qWait(300);
    QVERIFY(rewound.isEmpty());
    QVERIFY(rewound.wait(3000));
    QVERIFY(loop->paused());
    QVERIFY(same(frameOf(loop), first));
    m_engine->setCover(Cover::logo(2));
    QVERIFY(same(frameOf(loop), first));
}

// A cut away rewinds at once; showing it again before the rewind lands must never bring back that old frame.
void TestEngine::reshownLoopNeverShowsItsOldFrame()
{
    const QString path = logo("event_loop.mp4");
    m_engine->setPictures({std::nullopt, LogoFile{LogoFile::Kind::loop, path}});
    const MpvPlayer *loop = m_engine->loopPlayer(path);
    QVERIFY(loop);
    QTRY_VERIFY_WITH_TIMEOUT(loop->isReady(), 5000);
    const QImage first = frameOf(loop);
    m_engine->show(Base::logo(2));
    QTest::qWait(1000);
    const QImage middle = composed();
    QVERIFY(differs(middle, first));

    m_engine->show(Base::black());
    QElapsedTimer clock;
    clock.start();
    while (!loop->paused() && clock.elapsed() < 2000)
        QCoreApplication::processEvents();
    QVERIFY(loop->paused());
    m_engine->show(Base::logo(2));
    const QImage again = composed();
    QVERIFY2(!same(again, middle), "the re-shown loop showed its old mid-loop frame");
    QVERIFY2(isBlack(again) || same(again, first), "the re-shown loop showed a frame other than its first");
    QTRY_VERIFY_WITH_TIMEOUT(!isBlack(composed()), 2000);
    QTRY_VERIFY(!loop->paused());
}

void TestEngine::picturesAndClipsAreUpright()
{
    QTemporaryDir folder;
    QImage card(64, 64, QImage::Format_RGB32);
    QPainter painter(&card);
    painter.fillRect(0, 0, 64, 32, Qt::red);
    painter.fillRect(0, 32, 64, 32, Qt::blue);
    painter.end();
    const QString path = folder.filePath("red-over-blue.png");
    QVERIFY(card.save(path));
    m_engine->setPictures({LogoFile{LogoFile::Kind::image, path}});
    m_engine->show(Base::logo(1));
    const QImage shown = composed();
    QVERIFY(distance(at(shown, 0.5, 0.25), qRgb(255, 0, 0)) < 30);
    QVERIFY(distance(at(shown, 0.5, 0.75), qRgb(0, 0, 255)) < 30);
    // Fitted into 16:9 on black.
    QVERIFY(isBlack(shown.copy(0, 0, 40, 180)));

    // SMPTE bars: the yellow bar is in the upper part, a black box in the bottom row.
    QVERIFY(loadReady(Slot::a, clip("02_smpte.mp4")));
    const QImage bars = frameOf(m_engine->player(Slot::a));
    const QRgb yellow = at(bars, 0.3, 0.3);
    QVERIFY(qRed(yellow) > 150 && qGreen(yellow) > 150 && qBlue(yellow) < 80);
    QVERIFY(distance(at(bars, 0.2, 0.9), qRgb(0, 0, 0)) < 30);
}

void TestEngine::breakScreenShowsItsTextAndDropsTheCountdownAtZero()
{
    m_engine->setDefaultBreakTitle("Intermission");
    const BreakItem item{20, true, std::nullopt};
    m_engine->show(Base::breakScreen(item, monotonicSeconds()));
    QCOMPARE(m_engine->breakTitle(), QString("Intermission"));
    const QImage running = composed();
    QVERIFY2(!isBlack(running), "the break screen is black");
    // White text in the middle band, black at the edges.
    QVERIFY(isBlack(running.copy(0, 0, 10, 180)));
    // Started 20 minutes ago: the countdown is gone, the title holds.
    m_engine->show(Base::breakScreen(item, monotonicSeconds() - 20 * 60));
    const QImage over = composed();
    QVERIFY(!isBlack(over));
    QVERIFY2(differs(over, running), "the countdown is still drawn at 0:00");
    m_engine->show(Base::black());
    QVERIFY(isBlack(composed()));
}

// A Mac path or a file that is gone never reaches mpv, which could find something else under that name.
void TestEngine::missingClipFailsWithoutReachingMpv()
{
    QSignalSpy failed(m_engine.get(), &Engine::loadError);
    m_engine->load(Slot::a, samples + "/clips/gone.mp4", 0);
    QVERIFY(failed.wait(1000));
    QCOMPARE(failed.at(0).at(1).toString(), samples + "/clips/gone.mp4");
    QCOMPARE(failed.at(0).at(2).value<LoadFailure>(), LoadFailure::CannotLoad);
    QVERIFY(!m_engine->isReady(Slot::a));
    QVERIFY(m_engine->player(Slot::a)->file().isEmpty());
}

int main(int argc, char *argv[])
{
#ifdef Q_OS_MACOS
    // The offscreen platform has no OpenGL on macOS: cocoa with offscreen surfaces only, no window, no Dock icon.
    qputenv("QT_QPA_PLATFORM", "cocoa");
    qputenv("QT_MAC_DISABLE_FOREGROUND_APPLICATION_TRANSFORM", "1");
#endif
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
    QGuiApplication app(argc, argv);
    // libmpv refuses any other numeric locale.
    std::setlocale(LC_NUMERIC, "C");
    TestEngine test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_engine.moc"
