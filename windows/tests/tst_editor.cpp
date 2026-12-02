#include "appmodel.h"
#include "editlist.h"
#include "editorpanel.h"
#include "keyinput.h"
#include "paths.h"

#include <QApplication>
#include <QDir>
#include <QDropEvent>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QMimeData>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>
#include <QVBoxLayout>
#include <memory>

// The editor (AppModel.swift's edit mode) on the Windows path: model edits, autosave, drops and the text fields.
class TestEditor : public QObject
{
    Q_OBJECT

private slots:
    void enterInATextFieldNeverReachesGo();
    void escapeAndAClickElsewhereEndTyping();
    void typedTextIsSavedBeforeAPickerOrAnotherShow();
    void aLiveRowCannotBeMovedOrDeleted();
    void aDropStartsEditingOnlyWhereTheMacAppDoes();
    void deleteNeedsTwoPresses();
    void concertLockRefusesEditsUntilUnlocked();
    void anEditAutosavesWhatTheCoreWriterWrites();
    void savedShowsMatchTheMacBytes_data();
    void savedShowsMatchTheMacBytes();
    void savedForDecidesWhereAPictureGoes();
    void aBrokenDefaultSetIsMovedAsideOnlyByAChange();
    void anUnreadableDefaultSetIsNeverReplaced();
    void aDefaultSetFromANewerAppIsNeverReplaced();
};

namespace {
class FakePlayer : public Player
{
public:
    std::vector<Effects> applied;
    std::vector<std::optional<LogoFile>> pictures;

    void apply(const Effects &effects) override { applied.push_back(effects); }
    void setPictures(const std::vector<std::optional<LogoFile>> &files) override { pictures = files; }
    bool showable(int number) const override
    {
        return number >= 1 && number <= int(pictures.size()) && pictures[number - 1];
    }
    std::optional<PlayTime> time(Slot) const override { return std::nullopt; }
    QString file(Slot) const override { return {}; }
    void setDefaultBreakTitle(const QString &) override {}

    bool showed()
    {
        bool found = false;
        for (const Effects &effects : applied) {
            for (const Effect &effect : effects)
                found = found || effect.kind == Effect::Kind::show;
        }
        applied.clear();
        return found;
    }
};

QByteArray read(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

void write(const QString &path, const QByteArray &content)
{
    QDir().mkpath(paths::folder(path));
    QFile file(path);
    if (file.open(QIODevice::WriteOnly))
        file.write(content);
}

// A model with its settings in one temporary folder and its shows in another, on a clock the test moves.
struct Rig
{
    QTemporaryDir settingsFolder;
    QTemporaryDir showFolder;
    FakePlayer player;
    double now = 0;
    std::unique_ptr<Settings> settings;
    std::unique_ptr<AppModel> model;

    explicit Rig(const QByteArray &defaultSet = {})
    {
        if (!defaultSet.isEmpty())
            write(settingsFolder.filePath("slots.json"), defaultSet);
        settings = std::make_unique<Settings>(settingsFolder.path());
        model = std::make_unique<AppModel>(&player, settings.get(), [this] { return now; });
    }

    // Symlinks resolved (macOS /var is /private/var), as the core's relative paths compare real folders.
    QString root() const { return QFileInfo(showFolder.path()).canonicalFilePath(); }
    QString path(const QString &name) const { return root() + '/' + name; }
    EditMode &editor() { return model->editor(); }

    // a.movie.json: clip 01, black, clip 02; gala.concert.json: black, the movie, logo 1.
    QString movie()
    {
        write(path("a.movie.json"), R"({"format": 1, "title": "A", "items": [{"type": "clip", "file": "01_x.mp4"},
            {"type": "black"}, {"type": "clip", "file": "02_y.mp4"}]})");
        return path("a.movie.json");
    }
    QString concert()
    {
        movie();
        write(path("gala.concert.json"), R"({"format": 1, "title": "Gala", "items": [{"type": "black"},
            {"type": "movie", "file": "a.movie.json"}, {"type": "logo", "logo": 1}]})");
        return path("gala.concert.json");
    }

    void press(Command::Kind kind, Mode mode = Mode::rehearsal)
    {
        Command command{kind};
        command.mode = mode;
        model->send(command);
        model->send(command);
    }
    void goLive(int index)
    {
        model->send(Command::arm(index));
        model->send({Command::Kind::go});
    }
};

Place at(const QString &file, int index)
{
    return Place{file, index};
}

// The control window's part: every key the window gets goes to the model, as ControlWindow::keyPressEvent does.
class KeyHost : public QWidget
{
public:
    explicit KeyHost(AppModel *model) : m_model(model)
    {
        setFocusPolicy(Qt::StrongFocus);
        auto *column = new QVBoxLayout(this);
        panel = new EditorPanel(
            model, this, [](bool, const std::function<QStringList()> &) { return QStringList(); }, this);
        other = new QLabel(QStringLiteral("elsewhere"), this);
        column->addWidget(panel);
        column->addWidget(other);
        QObject::connect(model, &AppModel::changed, panel, [this] { panel->refresh(m_model->texts()); });
        resize(500, 700);
    }

    EditorPanel *panel = nullptr;
    QLabel *other = nullptr;

    EditField *field(Field::Kind kind) const
    {
        for (QLineEdit *line : panel->findChildren<QLineEdit *>()) {
            auto *each = dynamic_cast<EditField *>(line);
            if (each && each->isVisible() && each->field() && each->field()->kind == kind)
                return each;
        }
        return nullptr;
    }

protected:
    void keyPressEvent(QKeyEvent *event) override
    {
        if (m_model->keyPress(KeyPress::from(*event)))
            event->accept();
    }
    bool focusNextPrevChild(bool) override { return false; }

private:
    AppModel *m_model;
};

bool showHost(KeyHost &host)
{
    host.show();
    host.activateWindow();
    return QTest::qWaitForWindowActive(&host);
}
} // namespace

void TestEditor::enterInATextFieldNeverReachesGo()
{
    Rig rig;
    const QString movie = rig.movie();
    QVERIFY(rig.model->open(movie));
    KeyHost host(rig.model.get());
    QVERIFY(showHost(host));
    rig.editor().toggleEditing();
    rig.editor().select(at(movie, 0));
    // NEXT is the black between the clips, so a GO would show it.
    rig.model->send(Command::arm(1));
    rig.player.applied.clear();
    EditField *title = host.field(Field::Kind::clipTitle);
    QVERIFY(title);
    title->setFocus();
    QVERIFY(title->hasFocus());
    QVERIFY(rig.editor().typing());
    QCOMPARE(rig.model->banner()->kind, Banner::Kind::typing);

    QTest::keyClicks(title, "Opening");
    for (const Qt::Key key : {Qt::Key_Up, Qt::Key_Down, Qt::Key_Space, Qt::Key_Tab, Qt::Key_F5})
        QTest::keyClick(title, key);
    QTest::keyClick(title, Qt::Key_Return);
    QVERIFY(!rig.player.showed());
    QCOMPARE(rig.model->state().armedIndex(), std::optional<int>(1));
    QVERIFY(!title->hasFocus());
    QVERIFY(!rig.editor().typing());
    QVERIFY(!rig.model->banner());
    QCOMPARE(rig.model->document()->item(at(movie, 0))->clip.title, std::optional<QString>("Opening"));
    QVERIFY(read(movie).contains("\"title\" : \"Opening\""));

    QVERIFY(!dynamic_cast<EditField *>(QApplication::focusWidget()));
    QCOMPARE(QApplication::focusWidget(), static_cast<QWidget *>(&host));

    // Typing is over, so the next Enter is GO again.
    QTest::keyClick(QApplication::focusWidget(), Qt::Key_Return);
    QVERIFY(rig.player.showed());
    QCOMPARE(rig.model->state().liveIndex(), std::optional<int>(1));

    // Esc gives the keys back the same way; GO auto-armed clip 02, ready here.
    rig.model->armedReady(*rig.model->state().armedSlot(), rig.model->state().cues()[2].url, 10);
    title->setFocus();
    QTest::keyClicks(title, " again");
    QTest::keyClick(title, Qt::Key_Escape);
    QVERIFY(!rig.player.showed());
    QVERIFY(!dynamic_cast<EditField *>(QApplication::focusWidget()));
    QCOMPARE(QApplication::focusWidget(), static_cast<QWidget *>(&host));
    QCOMPARE(title->text(), QStringLiteral("Opening"));
    QTest::keyClick(QApplication::focusWidget(), Qt::Key_Return);
    QVERIFY(rig.player.showed());
    QCOMPARE(rig.model->state().liveIndex(), std::optional<int>(2));
}

void TestEditor::escapeAndAClickElsewhereEndTyping()
{
    Rig rig;
    const QString movie = rig.movie();
    QVERIFY(rig.model->open(movie));
    KeyHost host(rig.model.get());
    QVERIFY(showHost(host));
    rig.editor().toggleEditing();
    rig.editor().select(at(movie, 0));
    const QByteArray saved = read(movie);
    EditField *brief = host.field(Field::Kind::brief);
    QVERIFY(brief);
    brief->setFocus();
    QTest::keyClicks(brief, "Wait");
    QTest::keyClick(brief, Qt::Key_Escape);
    QVERIFY(!brief->hasFocus());
    QVERIFY(!rig.editor().typing());
    QCOMPARE(brief->text(), QString());
    QCOMPARE(read(movie), saved);

    brief->setFocus();
    QTest::keyClicks(brief, "GO on the upbeat");
    QTest::mouseClick(host.other, Qt::LeftButton);
    QVERIFY(!brief->hasFocus());
    QVERIFY(!rig.editor().typing());
    QCOMPARE(rig.model->document()->item(at(movie, 0))->clip.brief, std::optional<QString>("GO on the upbeat"));
}

void TestEditor::typedTextIsSavedBeforeAPickerOrAnotherShow()
{
    Rig rig;
    const QString movie = rig.movie();
    const QString other = rig.path("b/b.movie.json");
    write(other, R"({"format": 1, "title": "B", "items": []})");
    const QByteArray otherSaved = read(other);
    QVERIFY(rig.model->open(movie));
    KeyHost host(rig.model.get());
    QVERIFY(showHost(host));
    rig.editor().toggleEditing();
    rig.editor().select(at(movie, 0));

    // What ControlWindow::pickFiles does before any picker opens.
    EditField *title = host.field(Field::Kind::clipTitle);
    QVERIFY(title);
    title->setFocus();
    QTest::keyClicks(title, "Overture");
    host.panel->endTyping();
    QVERIFY(!dynamic_cast<EditField *>(QApplication::focusWidget()));
    QVERIFY(read(movie).contains("\"title\" : \"Overture\""));

    // Typed, never committed, then another show opens: the text lands in its own show.
    EditField *brief = host.field(Field::Kind::brief);
    QVERIFY(brief);
    brief->setFocus();
    QTest::keyClicks(brief, "Wait for the downbeat");
    QVERIFY(rig.model->open(other));
    QCOMPARE(rig.model->document()->title(), QStringLiteral("B"));
    QVERIFY(read(movie).contains("\"brief\" : \"Wait for the downbeat\""));
    QCOMPARE(read(other), otherSaved);
}

void TestEditor::aLiveRowCannotBeMovedOrDeleted()
{
    Rig rig;
    const QString concert = rig.concert();
    const QString movie = rig.path("a.movie.json");
    QVERIFY(rig.model->open(concert));
    rig.editor().toggleEditing();
    // Cue 2 is the movie's black: its own item and the movie's concert entry are both locked.
    rig.goLive(2);
    QCOMPARE(rig.model->state().liveIndex(), std::optional<int>(2));
    const QByteArray concertSaved = read(concert);
    const QByteArray movieSaved = read(movie);
    QVERIFY(rig.editor().isLocked(at(movie, 1)));
    QVERIFY(rig.editor().isLocked(at(concert, 1)));
    QVERIFY(!rig.editor().isLocked(at(concert, 2)));

    for (const Place &place : {at(movie, 1), at(concert, 1)}) {
        rig.editor().requestDelete(place);
        rig.editor().requestDelete(place);
        QCOMPARE(rig.editor().notice(), std::optional(EditNotice::refusedBy(EditRefusal::liveItemLocked)));
    }
    const std::vector<Row> rows = rig.model->document()->rows();
    rig.editor().drop(rig.editor().startDrag(at(movie, 1)), rows.front());
    rig.editor().drop(rig.editor().startDrag(at(concert, 1)), rows.back());
    QCOMPARE(read(concert), concertSaved);
    QCOMPARE(read(movie), movieSaved);
    QCOMPARE(rig.model->state().liveIndex(), std::optional<int>(2));

    // The rest moves around it, and the live cue follows.
    rig.editor().drop(rig.editor().startDrag(at(concert, 2)), rows.front());
    QCOMPARE(rig.model->document()->concert()->items.front().kind, Item::Kind::logo);
    QCOMPARE(rig.model->state().liveIndex(), std::optional<int>(3));
    QVERIFY(read(concert) != concertSaved);
}

void TestEditor::aDropStartsEditingOnlyWhereTheMacAppDoes()
{
    Rig rig;
    const QString clip = rig.path("03_z.mp4");
    write(clip, "not a video, only a name");
    QWidget list;
    new DropTarget(rig.model.get(), &list);
    const auto dropOnList = [&](QMimeData *data) {
        QDragEnterEvent enter(QPoint(5, 5), Qt::CopyAction, data, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&list, &enter);
        QDropEvent drop(QPointF(5, 5), Qt::CopyAction, data, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&list, &drop);
        return enter.isAccepted();
    };
    QMimeData files;
    files.setUrls({QUrl::fromLocalFile(clip)});

    // No show: nothing to edit.
    QVERIFY(!dropOnList(&files));
    QVERIFY(!rig.editor().editing());

    const QString movie = rig.movie();
    QVERIFY(rig.model->open(movie));
    // Text, as a row from another app, never starts editing.
    QMimeData text;
    text.setText(QStringLiteral("row-from-elsewhere"));
    QVERIFY(!dropOnList(&text));
    rig.editor().drop(QStringLiteral("row-from-elsewhere"), rig.model->document()->rows().back());
    QVERIFY(!rig.editor().editing());
    QCOMPARE(rig.model->document()->movies().at(movie).items.size(), size_t(3));

    // Concert, locked: refused; unlocked: the drop starts editing.
    rig.press(Command::Kind::requestMode, Mode::concert);
    QCOMPARE(rig.model->state().mode(), Mode::concert);
    QVERIFY(!dropOnList(&files));
    QVERIFY(!rig.editor().editing());
    rig.press(Command::Kind::unlockEditing);
    QVERIFY(rig.model->state().editUnlocked());
    QVERIFY(dropOnList(&files));
    QVERIFY(rig.editor().editing());
    QCOMPARE(rig.model->document()->movies().at(movie).items.back().clip.file, QStringLiteral("03_z.mp4"));
    QVERIFY(read(movie).contains("03_z.mp4"));

    // Rehearsal: a drop starts editing too.
    rig.editor().lockEditing();
    rig.press(Command::Kind::requestMode, Mode::rehearsal);
    QVERIFY(!rig.editor().editing());
    QVERIFY(dropOnList(&files));
    QVERIFY(rig.editor().editing());
}

void TestEditor::deleteNeedsTwoPresses()
{
    Rig rig;
    const QString movie = rig.movie();
    QVERIFY(rig.model->open(movie));
    rig.editor().toggleEditing();
    const QByteArray saved = read(movie);
    const Place black = at(movie, 1);

    rig.editor().requestDelete(black);
    QCOMPARE(rig.model->banner()->kind, Banner::Kind::confirmDelete);
    QCOMPARE(rig.model->banner()->place, black);
    QCOMPARE(rig.model->texts().confirmDelete(rig.editor().name(black, rig.model->texts())),
             QStringLiteral("Kattints újra a törléshez: Fekete (3 mp)"));
    QCOMPARE(read(movie), saved);

    // Too late: the first press has run out, so this one only asks again.
    rig.now += ShowState::confirmWindow + 0.1;
    rig.model->tick();
    QVERIFY(!rig.model->banner());
    rig.editor().requestDelete(black);
    QCOMPARE(read(movie), saved);

    // Any show key in between cancels it.
    rig.model->send({Command::Kind::armNext});
    QVERIFY(!rig.editor().deletePending());
    rig.editor().requestDelete(black);
    QCOMPARE(read(movie), saved);

    rig.now += 1;
    rig.editor().requestDelete(black);
    QVERIFY(!rig.model->banner());
    QCOMPARE(rig.model->document()->movies().at(movie).items.size(), size_t(2));
    QVERIFY(read(movie) != saved);
}

void TestEditor::concertLockRefusesEditsUntilUnlocked()
{
    Rig rig;
    const QString concert = rig.concert();
    QVERIFY(rig.model->open(concert));
    rig.editor().toggleEditing();
    rig.editor().select(at(concert, 0));
    rig.press(Command::Kind::requestMode, Mode::concert);
    QCOMPARE(rig.model->state().mode(), Mode::concert);
    QVERIFY(!rig.editor().editing());
    QVERIFY(!rig.editor().selection());

    const QByteArray saved = read(concert);
    rig.editor().toggleEditing();
    QVERIFY(!rig.editor().editing());
    rig.editor().add(Item{Item::Kind::black});
    rig.editor().edit(Edit{Edit::Kind::renameConcert, {}, {}, {}, {}, {}, 0, QStringLiteral("Changed")});
    QCOMPARE(read(concert), saved);

    // One click only asks; the second within the window unlocks.
    rig.editor().unlockEditing();
    QVERIFY(!rig.model->state().editUnlocked());
    QCOMPARE(rig.model->banner()->notice.kind, Notice::Kind::confirmUnlock);
    rig.editor().unlockEditing();
    QVERIFY(rig.model->state().editUnlocked());
    rig.editor().toggleEditing();
    QVERIFY(rig.editor().editing());
    rig.editor().add(Item{Item::Kind::black});
    QCOMPARE(rig.model->document()->concert()->items.size(), size_t(4));
    QVERIFY(read(concert) != saved);

    rig.editor().lockEditing();
    QVERIFY(!rig.model->state().editUnlocked());
    QVERIFY(!rig.editor().editing());
}

void TestEditor::anEditAutosavesWhatTheCoreWriterWrites()
{
    Rig rig;
    const QString movie = rig.movie();
    QVERIFY(rig.model->open(movie));
    rig.editor().toggleEditing();
    const auto written = [&] { return (ShowLoader::text(rig.model->document()->movies().at(movie)) + '\n').toUtf8(); };

    rig.editor().select(at(movie, 0));
    rig.editor().add(Item{Item::Kind::black});
    QCOMPARE(rig.editor().selection(), std::optional(at(movie, 1)));
    QCOMPARE(read(movie), written());

    Field planned{Field::Kind::plannedEnd, at(movie, 0)};
    rig.editor().setDraft(planned, QStringLiteral("1:15,5"));
    rig.editor().commit(planned);
    QCOMPARE(rig.model->document()->item(at(movie, 0))->clip.plannedEndS, std::optional<double>(75.5));
    QCOMPARE(read(movie), written());
    QVERIFY(read(movie).contains("\"planned_end_s\" : 75.5"));

    const QByteArray saved = read(movie);
    rig.editor().setDraft(planned, QStringLiteral("soon"));
    rig.editor().commit(planned);
    QCOMPARE(rig.editor().notice()->kind, EditNotice::Kind::invalidTime);
    QCOMPARE(rig.model->status().front().text, QStringLiteral("Érvénytelen idő, így írd: 3:25"));
    QCOMPARE(read(movie), saved);

    // A file the editor cannot write leaves the show in memory and says so.
    QVERIFY(QFile::remove(movie));
    QVERIFY(QDir().mkpath(movie));
    rig.now += AppModel::noticeSeconds;
    rig.model->tick();
    rig.editor().add(Item{Item::Kind::black});
    QCOMPARE(rig.model->document()->movies().at(movie).items.size(), size_t(5));
    QCOMPARE(rig.model->status().front().text.left(29), QStringLiteral("Nem sikerült menteni: a.movie"));
}

// Tests/vectors/document.json, autosave cases: each edit through the editor saves the bytes the Mac app saved.
void TestEditor::savedShowsMatchTheMacBytes_data()
{
    QTest::addColumn<QJsonObject>("entry");
    QFile file(QString(SUBITO_ROOT) + "/Tests/vectors/document.json");
    QVERIFY(file.open(QIODevice::ReadOnly));
    int count = 0;
    for (const QJsonValue &entry : QJsonDocument::fromJson(file.readAll()).object()["cases"].toArray()) {
        if (!entry["input"]["autosave"].toBool())
            continue;
        QTest::newRow(qPrintable(entry["name"].toString())) << entry.toObject();
        ++count;
    }
    QVERIFY(count >= 10);
}

void TestEditor::savedShowsMatchTheMacBytes()
{
    QFETCH(QJsonObject, entry);
    Rig rig;
    const QString root = rig.root();
    const auto path = [&](const QJsonValue &value) {
        const QString text = value.toString();
        return text.startsWith(QLatin1String("$ROOT/")) ? root + text.mid(5) : text;
    };
    const auto place = [&](const QJsonValue &value) {
        const QString text = value.toString();
        const qsizetype hash = text.lastIndexOf('#');
        return Place{path(text.left(hash)), text.mid(hash + 1).toInt()};
    };
    const QJsonObject input = entry["input"].toObject();
    const QJsonObject files = input["files"].toObject();
    for (auto file = files.begin(); file != files.end(); ++file)
        write(root + '/' + file.key(), QJsonDocument(file.value().toObject()).toJson(QJsonDocument::Compact));
    QVERIFY(rig.model->open(path(input["open"])));
    rig.editor().toggleEditing();

    const QJsonArray steps = input["steps"].toArray();
    const QJsonArray expected = entry["expected"].toObject()["steps"].toArray();
    std::map<QString, QByteArray> last;
    for (int index = 0; index < steps.size(); ++index) {
        const QJsonObject step = steps[index].toObject();
        if (!step.contains("edit"))
            continue;
        const QJsonObject wrapper = step["edit"].toObject();
        const QString tag = wrapper.keys().front();
        const QJsonObject fields = wrapper[tag].toObject();
        Edit edit;
        edit.place = place(fields["at"]);
        edit.text = fields[fields.contains("title") ? "title" : "text"].toString();
        if (tag == QLatin1String("insert")) {
            edit.kind = Edit::Kind::insert;
            edit.item = Item::decode(json::Decoder(fields["item"], {}));
        } else if (tag == QLatin1String("renameConcert")) {
            edit.kind = Edit::Kind::renameConcert;
            edit.text = wrapper[tag].toString();
        } else if (tag == QLatin1String("renameMovie")) {
            edit.kind = Edit::Kind::renameMovie;
            edit.file = path(fields["file"]);
        } else if (tag == QLatin1String("renameClip")) {
            edit.kind = Edit::Kind::renameClip;
        } else if (tag == QLatin1String("setBrief")) {
            edit.kind = Edit::Kind::setBrief;
        } else if (tag == QLatin1String("setBreakText")) {
            edit.kind = Edit::Kind::setBreakText;
        } else if (tag == QLatin1String("setClipTimes")) {
            edit.kind = Edit::Kind::setClipTimes;
            if (fields["plannedEnd"].isDouble())
                edit.plannedEndS = fields["plannedEnd"].toDouble();
            if (fields["tail"].isDouble())
                edit.tailS = fields["tail"].toDouble();
        } else if (tag == QLatin1String("setBreak")) {
            edit.kind = Edit::Kind::setBreak;
            edit.minutes = fields["minutes"].toDouble();
            edit.countdown = fields["countdown"].toBool();
        } else if (tag == QLatin1String("replaceClipFile")) {
            edit.kind = Edit::Kind::replaceClipFile;
            edit.file = path(fields["file"]);
        } else if (tag == QLatin1String("setPicture")) {
            edit.kind = Edit::Kind::setPicture;
            edit.number = fields["picture"].toInt();
            const QJsonValue to = fields["to"];
            if (to == QJsonValue("empty"))
                edit.change = {SlotOverride::Kind::empty};
            else if (to.isObject())
                edit.change = SlotOverride::own({to["name"].toString(), path(to["file"])});
        } else {
            QFAIL(qPrintable("edit not replayed here: " + tag));
        }
        std::map<QString, QByteArray> before;
        for (auto file = files.begin(); file != files.end(); ++file)
            before[file.key()] = read(root + '/' + file.key());
        rig.editor().edit(edit);
        const QJsonObject saved = expected[index].toObject()["saved"].toObject();
        for (auto file = files.begin(); file != files.end(); ++file) {
            const QString key = "$ROOT/" + file.key();
            const QByteArray bytes = read(root + '/' + file.key());
            if (!saved.contains(key)) {
                QVERIFY2(bytes == before[file.key()], qPrintable(file.key() + " changed by step " + tag));
                continue;
            }
            QStringList lines;
            for (const QJsonValue &line : saved[key].toArray())
                lines << line.toString();
            last[file.key()] = lines.join('\n').toUtf8();
            QVERIFY2(bytes == last[file.key()],
                     qPrintable(file.key() + " differs after step " + tag + ":\n" + QString::fromUtf8(bytes) +
                                "instead of\n" + QString::fromUtf8(last[file.key()])));
        }
    }

    // The same check as git sees it, so a mismatch prints as a diff.
    const QString git = QStandardPaths::findExecutable("git");
    if (git.isEmpty() || last.empty())
        return;
    QTemporaryDir mac;
    for (const auto &[name, bytes] : last)
        write(mac.filePath(name), bytes);
    for (const auto &[name, bytes] : last) {
        QProcess diff;
        diff.start(git, {"diff", "--no-index", "--exit-code", mac.filePath(name), root + '/' + name});
        QVERIFY(diff.waitForFinished());
        QVERIFY2(diff.exitCode() == 0, diff.readAllStandardOutput().constData());
    }
}

void TestEditor::savedForDecidesWhereAPictureGoes()
{
    Rig rig(R"({"format": 1, "logos": ["/pictures/logo1.png"]})");
    const QString concert = rig.concert();
    const QString slotsJson = rig.settingsFolder.filePath("slots.json");
    QVERIFY(rig.model->open(concert));
    rig.editor().toggleEditing();

    // In edit mode a click selects and says so; the scope starts at This concert only.
    rig.player.applied.clear();
    rig.model->clickPicture(3);
    QCOMPARE(rig.editor().selectedPicture(), std::optional<int>(3));
    QCOMPARE(rig.editor().notice()->kind, EditNotice::Kind::clickSelects);
    QCOMPARE(rig.editor().pictureScope(), PictureScope::thisConcert);
    QVERIFY(rig.player.applied.empty());

    const QByteArray defaults = read(slotsJson);
    rig.editor().setPictureFile(3, rig.path("slots/sponsor.png"));
    QCOMPARE(read(slotsJson), defaults);
    QVERIFY(read(concert).contains("\"file\" : \"slots/sponsor.png\""));
    QCOMPARE(rig.model->pictures()[2]->source, PictureSource::concert);

    // Every concert writes the default set and drops this concert's own copy, so it shows at once.
    rig.editor().setPictureScope(PictureScope::everyConcert);
    rig.editor().setPictureFile(3, rig.path("slots/thanks.png"));
    QVERIFY(read(slotsJson).contains(rig.path("slots/thanks.png").toUtf8()));
    QVERIFY(!read(concert).contains("slots"));
    QCOMPARE(rig.model->pictures()[2]->source, PictureSource::defaultSet);

    // A new picture selection starts at This concert only again; Empty needs two presses.
    rig.editor().selectPicture(1);
    QCOMPARE(rig.editor().pictureScope(), PictureScope::thisConcert);
    rig.editor().requestEmptyPicture(1);
    QCOMPARE(rig.model->banner()->kind, Banner::Kind::confirmEmpty);
    QVERIFY(rig.model->pictures()[0]);
    rig.editor().requestEmptyPicture(1);
    QVERIFY(!rig.model->pictures()[0]);
    QVERIFY(read(concert).contains("\"logos\" : [\n    \"\"\n  ]"));
    rig.editor().resetPicture(1);
    QVERIFY(rig.model->pictures()[0]);
}

void TestEditor::aBrokenDefaultSetIsMovedAsideOnlyByAChange()
{
    const QByteArray broken = "{ this is the owner's half-typed slots.json";
    Rig rig(broken);
    const QString slotsJson = rig.settingsFolder.filePath("slots.json");
    QCOMPARE(rig.model->problems().front().kind, Problem::Kind::defaultSet);
    const QString movie = rig.movie();
    QVERIFY(rig.model->open(movie));
    rig.editor().toggleEditing();
    rig.editor().add(Item{Item::Kind::black});
    QCOMPARE(read(slotsJson), broken);

    // A single movie saves only for every concert; the broken file goes aside, never lost.
    rig.editor().selectPicture(4);
    QCOMPARE(rig.editor().pictureScope(), PictureScope::everyConcert);
    rig.editor().setPictureFile(4, rig.path("cafe.png"));
    QVERIFY(read(slotsJson).contains(rig.path("cafe.png").toUtf8()));
    const QStringList aside = QDir(rig.settingsFolder.path()).entryList({"slots.broken-*.json"});
    QCOMPARE(aside.size(), qsizetype(1));
    QCOMPARE(read(rig.settingsFolder.filePath(aside.front())), broken);
    for (const Problem &problem : rig.model->problems())
        QVERIFY(problem.kind != Problem::Kind::defaultSet);
    // The status line names the file it went to.
    QCOMPARE(rig.model->status().front().text, "A hibás slots.json félretéve: " + aside.front());
}

void TestEditor::anUnreadableDefaultSetIsNeverReplaced()
{
    const QByteArray defaults = R"({"format": 1, "logos": ["/pictures/logo1.png"]})";
    Rig rig(defaults);
    const QString slotsJson = rig.settingsFolder.filePath("slots.json");
    const QString concert = rig.concert();
    QVERIFY(rig.model->open(concert));
    rig.editor().toggleEditing();
    rig.editor().selectPicture(3);
    rig.editor().setPictureFile(3, rig.path("slots/own.png"));
    const QByteArray concertSaved = read(concert);
    QVERIFY(concertSaved.contains("slots/own.png"));

    // Held open by another program, or no permission: it exists but cannot be read.
    QVERIFY(QFile::setPermissions(slotsJson, QFileDevice::Permissions()));
    QFile probe(slotsJson);
    if (probe.open(QIODevice::ReadOnly))
        QSKIP("this account reads files without permission");
    rig.editor().setPictureScope(PictureScope::everyConcert);
    rig.editor().setPictureFile(3, rig.path("slots/thanks.png"));
    rig.editor().setDefaultPicture(1, {});
    QVERIFY(QFile::setPermissions(slotsJson, QFileDevice::ReadOwner | QFileDevice::WriteOwner));
    QCOMPARE(read(slotsJson), defaults);
    QCOMPARE(read(concert), concertSaved);
    QVERIFY(QDir(rig.settingsFolder.path()).entryList({"slots.broken-*.json"}).isEmpty());
    QCOMPARE(rig.model->pictures()[2]->source, PictureSource::concert);
    QVERIFY(rig.model->pictures()[0]);
    QCOMPARE(rig.model->status().front().text,
             QStringLiteral("A slots.json nem olvasható (más program használja, vagy nincs jogosultság), a kép nincs "
                            "mentve"));

    // Readable again: the same change goes through and the problem goes with it.
    rig.editor().setPictureFile(3, rig.path("slots/thanks.png"));
    QVERIFY(read(slotsJson).contains(rig.path("slots/thanks.png").toUtf8()));
    QCOMPARE(rig.model->pictures()[2]->source, PictureSource::defaultSet);
    for (const Problem &problem : rig.model->problems())
        QVERIFY(problem.kind != Problem::Kind::defaultSetUnreadable);
}

void TestEditor::aDefaultSetFromANewerAppIsNeverReplaced()
{
    // Valid for the app that wrote it: never moved aside, never written over, and the concert keeps its copy.
    const QByteArray defaults = R"({"format": 2, "logos": ["/pictures/logo1.png"]})";
    Rig rig(defaults);
    const QString slotsJson = rig.settingsFolder.filePath("slots.json");
    const QString concert = rig.concert();
    QVERIFY(rig.model->open(concert));
    rig.editor().toggleEditing();
    rig.editor().selectPicture(3);
    rig.editor().setPictureFile(3, rig.path("slots/own.png"));
    const QByteArray concertSaved = read(concert);
    QVERIFY(concertSaved.contains("slots/own.png"));

    rig.editor().setPictureScope(PictureScope::everyConcert);
    rig.editor().setPictureFile(3, rig.path("slots/thanks.png"));
    rig.editor().setDefaultPicture(1, {});
    QCOMPARE(read(slotsJson), defaults);
    QCOMPARE(read(concert), concertSaved);
    QVERIFY(QDir(rig.settingsFolder.path()).entryList({"slots.broken-*.json"}).isEmpty());
    bool shown = false;
    for (const Problem &problem : rig.model->problems())
        shown = shown || (problem.kind == Problem::Kind::defaultSet && problem.showError &&
                          problem.showError->kind == ShowError::Kind::unsupportedFormat);
    QVERIFY(shown);
}

int main(int argc, char *argv[])
{
    // Real widgets, never a window on this Mac's screen, whoever starts the test.
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    TestEditor test;
    QTEST_SET_MAIN_SOURCE_PATH
    return QTest::qExec(&test, argc, argv);
}

#include "tst_editor.moc"
