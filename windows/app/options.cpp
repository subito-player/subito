#include "options.h"

#include <QFile>
#include <QStringDecoder>
#include <mpv/client.h>

namespace {
QByteArray text(const QString &path, QStringList *warnings)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const QByteArray bytes = file.readAll();
    if (bytes.startsWith("\xEF\xBB\xBF"))
        return bytes.mid(3);
    const bool little = bytes.startsWith("\xFF\xFE");
    if (little || bytes.startsWith("\xFE\xFF")) {
        QStringDecoder decoder(little ? QStringDecoder::Utf16LE : QStringDecoder::Utf16BE);
        *warnings << "options.txt is UTF-16, read anyway; save it as UTF-8";
        return QString(decoder(bytes.mid(2))).toUtf8();
    }
    if (bytes.contains('\0')) {
        *warnings << "options.txt must be UTF-8 (it has NUL bytes, like UTF-16 without a byte order mark), ignored";
        return {};
    }
    return bytes;
}
} // namespace

Options Options::read(const QString &path)
{
    Options options;
    for (const QByteArray &raw : text(path, &options.warnings).split('\n')) {
        const QByteArray line = raw.trimmed();
        const int equals = line.indexOf('=');
        if (line.isEmpty() || line.startsWith('#'))
            continue;
        if (equals < 1) {
            options.warnings << "options.txt: no key=value in \"" + QString::fromUtf8(line) + "\", ignored";
            continue;
        }
        const QByteArray key = line.left(equals).trimmed();
        const QByteArray value = line.mid(equals + 1).trimmed();
        if (key == "border")
            options.style.border = value == "1";
        else if (key == "inset")
            options.style.inset = value == "1";
        else if (key == "scaling")
            options.scaling = value != "0";
        else if (key == "lang")
            options.english = value == "en";
        else
            options.mpv.append({key, value});
        options.taken << QString::fromUtf8(key + '=' + value);
    }
    return options;
}

void Options::checkMpv()
{
    // Never initialized, so nothing in it opens a file, a window or a sound device.
    mpv_handle *probe = mpv_create();
    if (!probe)
        return;
    MpvOptions kept;
    for (const auto &[key, value] : mpv) {
        const int status = mpv_set_option_string(probe, key.constData(), value.constData());
        if (status == MPV_ERROR_OPTION_NOT_FOUND)
            warnings << "options.txt: unknown key \"" + QString::fromUtf8(key) +
                            "\", neither a Subito switch nor an mpv option, ignored";
        else if (status < 0)
            warnings << QString("options.txt: mpv refuses %1=%2 (%3), ignored")
                            .arg(QString::fromUtf8(key), QString::fromUtf8(value), mpv_error_string(status));
        else
            kept.append({key, value});
    }
    mpv_terminate_destroy(probe);
    mpv = kept;
}
