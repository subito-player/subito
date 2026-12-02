#include <QFile>
#include <QProcess>
#include <QTest>

class TestApp : public QObject
{
    Q_OBJECT

private slots:
    void versionPrintsAppEnvNameAndVersionFile();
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

QTEST_GUILESS_MAIN(TestApp)
#include "tst_app.moc"
