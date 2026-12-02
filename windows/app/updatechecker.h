#pragma once

#include "update.h"

#include <QByteArray>
#include <QObject>
#include <QPointer>
#include <QUrl>
#include <functional>
#include <optional>
#include <variant>

class QNetworkAccessManager;
class QNetworkReply;

// UpdateChecker.swift on QtNetwork: GitHub's latest release and its Windows zip; the model decides when, never concert.
class UpdateChecker : public QObject
{
    Q_OBJECT

public:
    static constexpr int timeoutMs = 10000;
    // A release answer is a few dozen KB; anything past this is no answer from GitHub.
    static constexpr qsizetype maxBodyBytes = 512 * 1024;

    // status 0: no answer at all (offline, timeout, TLS).
    struct Answer
    {
        int status = 0;
        QByteArray body;
    };
    using Done = std::function<void(const Answer &)>;
    // Tests answer from canned bytes; by default GitHub answers.
    using Fetch = std::function<void(const QUrl &url, const Done &done)>;
    using Result = std::variant<Update::Verdict, Update::Failure>;

    explicit UpdateChecker(QObject *parent = nullptr);
    // Aborts a reply in flight while this object is still whole.
    ~UpdateChecker() override;

    void setFetch(Fetch fetch) { m_fetch = std::move(fetch); }
    const std::optional<AppVersion> &running() const { return m_running; }
    bool checking() const { return m_checking; }
    const std::optional<Result> &result() const { return m_result; }

    void check();
    // A cancelled check leaves the last result alone.
    void cancel();

signals:
    void changed();

private:
    void finish(const Result &result);
    void fetchFromGitHub(const QUrl &url, const Done &done);

    std::optional<AppVersion> m_running;
    bool m_checking = false;
    std::optional<Result> m_result;
    Fetch m_fetch;
    // Bumped by every check and cancel, so a late answer never lands.
    quint64 m_generation = 0;
    QNetworkAccessManager *m_network = nullptr;
    QPointer<QNetworkReply> m_reply;
};
