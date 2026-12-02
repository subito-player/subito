#include "updatechecker.h"

#include "appinfo.h"
#include "log.h"

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSignalBlocker>

UpdateChecker::UpdateChecker(QObject *parent) : QObject(parent), m_running(AppVersion::parse(AppInfo::version)) {}

UpdateChecker::~UpdateChecker()
{
    // Silent: the model that relays changed() is being destroyed around this member.
    const QSignalBlocker quiet(this);
    cancel();
}

void UpdateChecker::check()
{
    if (m_checking)
        return;
    const QString repository = AppInfo::updateRepository;
    if (!m_running || repository.isEmpty()) {
        finish(Update::Failure{Update::Failure::Kind::notConfigured});
        return;
    }
    m_checking = true;
    logLine("update check");
    const quint64 generation = ++m_generation;
    const QUrl url("https://api.github.com/repos/" + repository + "/releases/latest");
    const Done done = [this, generation](const Answer &answer) {
        if (generation != m_generation)
            return;
        if (answer.status == 0) {
            finish(Update::Failure{Update::Failure::Kind::network});
        } else if (answer.status != 200) {
            finish(Update::Failure{Update::Failure::Kind::http, answer.status});
        } else if (answer.body.size() > maxBodyBytes) {
            finish(Update::Failure{Update::Failure::Kind::malformed});
        } else {
            try {
                finish(Update::verdict(*m_running, Update::release(answer.body, Update::Platform::windows)));
            } catch (const Update::Failure &failure) {
                finish(failure);
            }
        }
    };
    if (m_fetch)
        m_fetch(url, done);
    else
        fetchFromGitHub(url, done);
    emit changed();
}

void UpdateChecker::cancel()
{
    if (!m_checking)
        return;
    ++m_generation;
    m_checking = false;
    if (m_reply)
        m_reply->abort();
    logLine("update check cancelled");
    emit changed();
}

void UpdateChecker::finish(const Result &result)
{
    m_result = result;
    m_checking = false;
    if (const auto *failure = std::get_if<Update::Failure>(&result))
        logLine("update check failed: " + failure->name());
    else if (const Update::Verdict &verdict = std::get<Update::Verdict>(result))
        logLine(QString("update check: v%1 available, %2").arg(verdict->first.description(), verdict->second));
    else
        logLine("update check: up to date");
    emit changed();
}

void UpdateChecker::fetchFromGitHub(const QUrl &url, const Done &done)
{
    if (!m_network)
        m_network = new QNetworkAccessManager(this);
    QNetworkRequest request(url);
    request.setRawHeader("Accept", "application/vnd.github+json");
    // GitHub rejects a request without a user agent.
    request.setRawHeader("User-Agent", QString("%1/%2").arg(AppInfo::name, m_running->description()).toUtf8());
    request.setTransferTimeout(timeoutMs);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    QNetworkReply *reply = m_network->get(request);
    // Past the cap the transfer stalls until the timeout, then reads as malformed.
    reply->setReadBufferSize(maxBodyBytes + 1);
    m_reply = reply;
    connect(reply, &QNetworkReply::finished, this, [reply, done] {
        reply->deleteLater();
        const QVariant status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute);
        if (!status.isValid()) {
            logLine("update check: " + reply->errorString());
            done({});
            return;
        }
        done({status.toInt(), reply->read(maxBodyBytes + 1)});
    });
}
