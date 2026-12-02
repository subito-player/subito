#include "options.h"

#include <QFile>
#include <QTemporaryDir>
#include <QTest>
#include <clocale>

class TestOptions : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void byteOrderMarkIsSkipped();
    void notepadUnicodeIsRead();
    void utf16WithoutMarkIsRefused();
    void keysMpvDoesNotKnowAreDroppedWithAWarning();

private:
    Options read(const QByteArray &bytes);

    QTemporaryDir m_folder;
};

void TestOptions::initTestCase()
{
    // libmpv refuses any other numeric locale.
    std::setlocale(LC_NUMERIC, "C");
    QVERIFY(m_folder.isValid());
}

Options TestOptions::read(const QByteArray &bytes)
{
    const QString path = m_folder.filePath("options.txt");
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate) || file.write(bytes) != bytes.size())
        return {};
    file.close();
    return Options::read(path);
}

// Notepad's "UTF-8 with BOM": without the skip, the first key would be "\xEF\xBB\xBFborder" and go to mpv.
void TestOptions::byteOrderMarkIsSkipped()
{
    const Options options = read("\xEF\xBB\xBF"
                                 "border=1\r\nscaling=0\r\n");
    QVERIFY(options.style.border);
    QVERIFY(!options.scaling);
    QVERIFY(options.mpv.isEmpty());
    QVERIFY(options.warnings.isEmpty());
}

void TestOptions::notepadUnicodeIsRead()
{
    const QString text = "inset=1\r\nlang=en\r\n";
    QByteArray bytes("\xFF\xFE", 2);
    bytes.append(reinterpret_cast<const char *>(text.utf16()), text.size() * 2);
    const Options options = read(bytes);
    QVERIFY(options.style.inset);
    QVERIFY(options.english);
    QCOMPARE(options.warnings.size(), 1);
    QVERIFY(options.warnings.first().contains("UTF-16"));
}

void TestOptions::utf16WithoutMarkIsRefused()
{
    const QString text = "border=1\r\n";
    const Options options = read(QByteArray(reinterpret_cast<const char *>(text.utf16()), text.size() * 2));
    QVERIFY(!options.style.border);
    QVERIFY(options.mpv.isEmpty());
    QCOMPARE(options.warnings.size(), 1);
    QVERIFY(options.warnings.first().contains("must be UTF-8"));
}

void TestOptions::keysMpvDoesNotKnowAreDroppedWithAWarning()
{
    Options options = read("bordr=1\nhwdec=no\nno equals sign\n");
    QCOMPARE(options.mpv.size(), 2);
    options.checkMpv();
    QCOMPARE(options.mpv.size(), 1);
    QCOMPARE(options.mpv.first().first, QByteArray("hwdec"));
    QCOMPARE(options.warnings.size(), 2);
    QVERIFY(options.warnings.at(0).contains("no equals sign"));
    QVERIFY(options.warnings.at(1).contains("\"bordr\""));
}

QTEST_GUILESS_MAIN(TestOptions)
#include "tst_options.moc"
