#include <QFile>
#include <QProcess>
#include <QRegularExpression>
#include <QTest>

class TestApp : public QObject
{
    Q_OBJECT

private slots:
    void versionPrintsAppEnvNameAndVersionFile();
    void drillListMatchesTheHardwareRunSteps();
};

static QString readRepoFile(const char *name)
{
    QFile file(QString(SUBITO_ROOT) + '/' + name);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    return QString::fromUtf8(file.readAll());
}

void TestApp::versionPrintsAppEnvNameAndVersionFile()
{
    const QString version = readRepoFile("VERSION").trimmed();
    const QString key = "APP_NAME=";
    QString name;
    for (const QString &line : readRepoFile("app.env").split('\n')) {
        if (line.startsWith(key))
            name = line.mid(key.size());
    }
    QVERIFY(!version.isEmpty());
    QVERIFY(!name.isEmpty());

    QProcess app;
    app.start(SUBITO_APP, {"--version"});
    // A GUI start would never finish on its own.
    QVERIFY(app.waitForFinished(10000));
    QCOMPARE(app.exitStatus(), QProcess::NormalExit);
    QCOMPARE(app.exitCode(), 0);
    QCOMPARE(QString::fromUtf8(app.readAllStandardOutput()), name + ' ' + version + '\n');
}

// The owner follows HARDWARE-RUN-1.md while the app shows its own steps: both must name the same ones.
void TestApp::drillListMatchesTheHardwareRunSteps()
{
    QProcess app;
    app.start(SUBITO_APP, {"--drill", "--list"});
    QVERIFY(app.waitForFinished(10000));
    QCOMPARE(app.exitCode(), 0);
    const QStringList lines = QString::fromUtf8(app.readAllStandardOutput()).split('\n', Qt::SkipEmptyParts);
    static const QRegularExpression step("^(\\d+)\\. ([a-z0-9-]+): (.+) \\| (.+)$");
    QStringList listed;
    for (int i = 0; i < lines.size(); ++i) {
        const QRegularExpressionMatch match = step.match(lines.at(i));
        QVERIFY2(match.hasMatch(), qPrintable(lines.at(i)));
        QCOMPARE(match.captured(1).toInt(), i + 1);
        listed << match.captured(1) + ". " + match.captured(3);
    }
    QVERIFY(lines.size() >= 10);

    static const QRegularExpression heading("^### (\\d+\\. .+)$", QRegularExpression::MultilineOption);
    QStringList documented;
    for (const QRegularExpressionMatch &match : heading.globalMatch(readRepoFile("windows/HARDWARE-RUN-1.md")))
        documented << match.captured(1);
    QCOMPARE(documented, listed);
}

QTEST_GUILESS_MAIN(TestApp)
#include "tst_app.moc"
