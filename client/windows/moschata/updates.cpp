#include "client.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QVersionNumber>
#include <windows.h>

#include <bcrypt.h>

namespace
{
    const auto manifest = QStringLiteral("windows-downloads/latest.json");
    const auto base = QStringLiteral("https://raw.githubusercontent.com/rasincaredy-cmd/amnezia-client/");
    bool verified(const QByteArray &payload, QByteArray signature)
    {
        if (signature.size() != 64)
            return false;
        auto publicKey = QByteArray::fromBase64(
                "RUNTMSAAAAArTOW9RfxN/RXba+yZTHCXPFcK2PkjFvZquqwhtaj4mVVM5rJ+eYhZSPl31GRJbRe3czRlzeiF7ATLsbdZrc16");
        auto digest = QCryptographicHash::hash(payload, QCryptographicHash::Sha256);
        BCRYPT_ALG_HANDLE alg = nullptr;
        BCRYPT_KEY_HANDLE key = nullptr;
        if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_ECDSA_P256_ALGORITHM, nullptr, 0) != 0)
            return false;
        bool ok = BCryptImportKeyPair(alg, nullptr, BCRYPT_ECCPUBLIC_BLOB, &key,
                                      reinterpret_cast<PUCHAR>(publicKey.data()), publicKey.size(), 0)
                        == 0
                && BCryptVerifySignature(key, nullptr, reinterpret_cast<PUCHAR>(digest.data()), digest.size(),
                                         reinterpret_cast<PUCHAR>(signature.data()), signature.size(), 0)
                        == 0;
        if (key)
            BCryptDestroyKey(key);
        BCryptCloseAlgorithmProvider(alg, 0);
        return ok;
    }
}

void Client::scheduleUpdates()
{
    auto check = [this] {
        if (preferences.value("autoUpdate", true).toBool() && !installing)
            checkUpdates();
    };
    QTimer::singleShot(6000, this, check);
    auto *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, check);
    timer->start(6 * 60 * 60 * 1000);
}

void Client::updateFailed(const QString &reason)
{
    updating = false;
    nextHash.clear();
    nextVersion.clear();
    updateText = reason;
    emit changed();
}

void Client::checkUpdates()
{
    if (updating || installing || !nextHash.isEmpty())
        return;
    updating = true;
    updateText = tr("Проверяем обновления…");
    fetchUpdate(manifest, 0);
    emit changed();
}

QString Client::packagePath() const
{
    return QFileInfo(file).dir().filePath("MoschataVPN-update.msi");
}

void Client::fetchUpdate(const QString &resource, qint64 size)
{
    QNetworkRequest req(QUrl(base + resource));
    req.setTransferTimeout(30000);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    req.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    req.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    req.setRawHeader("Cache-Control", "no-cache");
    auto *reply = manager.get(req);
    updateReply = reply;
    const auto limit = size ? size : 8192;
    reply->setReadBufferSize(limit + 1);
    connect(reply, &QNetworkReply::readyRead, reply, [reply, limit] {
        if (reply->bytesAvailable() > limit)
            reply->abort();
    });
    QTimer::singleShot(size ? 900000 : 45000, reply, [reply] {
        if (reply->isRunning())
            reply->abort();
    });
    if (size)
        connect(reply, &QNetworkReply::downloadProgress, this, [this, reply, size](qint64 bytes, qint64) {
            if (updateReply != reply || bytes < 0)
                return;
            auto text = tr("Скачиваем %1 · %2%").arg(nextVersion).arg(qMin<qint64>(100, 100 * bytes / size));
            if (updateText != text) {
                updateText = text;
                emit changed();
            }
        });
    connect(reply, &QNetworkReply::finished, this, [this, reply, size] {
        reply->deleteLater();
        if (updateReply != reply)
            return;
        updateReply = nullptr;
        if (reply->error() != QNetworkReply::NoError
            || reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 200) {
            updateFailed(tr("Нет связи с GitHub. Повторите позже."));
            return;
        }
        auto bytes = reply->readAll();
        if (!size) {
            processManifest(bytes);
            return;
        }
        if (bytes.size() != size || QCryptographicHash::hash(bytes, QCryptographicHash::Sha256) != nextHash) {
            updateFailed(tr("Файл не прошёл проверку. Установка отменена."));
            return;
        }
        QSaveFile msi(packagePath());
        if (!msi.open(QIODevice::WriteOnly) || msi.write(bytes) != size || !msi.commit()) {
            updateFailed(tr("Не удалось сохранить обновление."));
            return;
        }
        updating = false;
        updateText = tr("Версия %1 готова к установке").arg(nextVersion);
        emit changed();
    });
}

void Client::processManifest(const QByteArray &bytes)
{
    auto doc = QJsonDocument::fromJson(bytes).object();
    const auto version = doc["version"].toString();
    const auto hash = doc["sha256"].toString();
    const auto revision = doc["revision"].toString();
    const auto size = doc["size"].toInteger();
    auto payload = QStringLiteral("%1\n%2\n%3\n%4").arg(version).arg(size).arg(hash, revision).toUtf8();
    if (!QRegularExpression(R"(^[0-9]{1,3}\.[0-9]{1,3}\.[0-9]{1,4}$)").match(version).hasMatch()
        || !QRegularExpression("^[0-9a-f]{64}$").match(hash).hasMatch()
        || !QRegularExpression("^[0-9a-f]{40}$").match(revision).hasMatch() || size < 1 || size > 100 * 1024 * 1024
        || !verified(payload,
                     QByteArray::fromBase64(doc["signature"].toString().toLatin1(),
                                            QByteArray::AbortOnBase64DecodingErrors))) {
        updateFailed(tr("Не удалось подтвердить подлинность обновления."));
        return;
    }
    if (QVersionNumber::fromString(version) <= QVersionNumber::fromString(QCoreApplication::applicationVersion())) {
        QFile::remove(packagePath());
        updateFailed(tr("Установлена последняя версия."));
        return;
    }
    nextHash = QByteArray::fromHex(hash.toLatin1());
    nextVersion = version;
    fetchUpdate(revision + "/MoschataVPN-Windows-x64.msi", size);
}

bool Client::launchUpdate()
{
    if (nextHash.isEmpty() || updating || installing || state != "idle")
        return false;
    QFile msi(packagePath());
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!msi.open(QIODevice::ReadOnly) || !hash.addData(&msi) || hash.result() != nextHash) {
        updateFailed(tr("Файл обновления изменился. Проверьте обновления снова."));
        return false;
    }
    wchar_t system[MAX_PATH] = { };
    const auto len = GetSystemDirectoryW(system, MAX_PATH);
    if (!len || len >= MAX_PATH
        || !QProcess::startDetached(QString::fromWCharArray(system) + "/msiexec.exe",
                                    { "/i", QDir::toNativeSeparators(packagePath()), "/norestart" })) {
        updateFailed(tr("Не удалось запустить установщик."));
        return false;
    }
    installing = true;
    return true;
}

void Client::installUpdate()
{
    if (launchUpdate())
        QCoreApplication::quit();
}

void Client::finishUpdates()
{
    if (preferences.value("autoUpdate", true).toBool() && !QCoreApplication::closingDown() && !qGuiApp->isSavingSession())
        launchUpdate();
}
