#include "client.h"
#include <QClipboard>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QProcess>
#include <QSaveFile>
#include <QSettings>
#include <QUuid>
#include <algorithm>
#include <windows.h>

#include <dpapi.h>
#include <winsvc.h>

namespace
{
    const auto runKey = QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run");
    const auto runName = QStringLiteral("MoschataVPN");

    QString startupCommand()
    {
        return "\"" + QDir::toNativeSeparators(QCoreApplication::applicationFilePath()) + "\" --tray";
    }

    QString volume(quint64 bytes)
    {
        static const QStringList units { Client::tr("Б"), Client::tr("КБ"), Client::tr("МБ"), Client::tr("ГБ"),
                                         Client::tr("ТБ") };
        double size = bytes;
        int i = 0;
        while (size >= 1024 && i < units.size() - 1) {
            size /= 1024;
            ++i;
        }
        return QString::number(size, 'f', i && size < 100 ? 1 : 0).replace('.', ',') + " " + units[i];
    }

    QString helper()
    {
        return QDir::toNativeSeparators(QCoreApplication::applicationDirPath() + "/MoschataTunnel.exe");
    }

    QByteArray protect(QByteArray bytes, bool encrypt)
    {
        DATA_BLOB input { DWORD(bytes.size()), reinterpret_cast<BYTE *>(bytes.data()) }, out { };
        if (!(encrypt ? CryptProtectData(&input, L"Moschata VPN", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN,
                                         &out)
                      : CryptUnprotectData(&input, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)))
            return { };
        QByteArray result(reinterpret_cast<char *>(out.pbData), out.cbData);
        SecureZeroMemory(out.pbData, out.cbData);
        LocalFree(out.pbData);
        return result;
    }

    QString key(int mode)
    {
        return mode == 0 ? "direct" : "relay";
    }

    bool validate(const QJsonArray &profiles)
    {
        QProcess process;
        process.start(helper(), { "--check" });
        if (!process.waitForStarted(2500))
            return false;
        process.write(QJsonDocument(profiles).toJson(QJsonDocument::Compact));
        process.closeWriteChannel();
        return process.waitForFinished(4500) && process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
    }
}

Client::Client(const QString &path, QObject *parent)
    : QObject(parent), preferences(path + ".settings", QSettings::IniFormat), file(path)
{
    QFile f(file);
    if (f.open(QIODevice::ReadOnly)) {
        data = QJsonDocument::fromJson(protect(f.readAll(), false)).object();
        if (data.isEmpty())
            message = tr("Не удалось открыть подписку. Добавьте ссылку заново.");
    }
    startup = QSettings(runKey, QSettings::NativeFormat).value(runName).toString() == startupCommand();
    const bool usedTeams = available(1) && QFileInfo::exists(QFileInfo(path).dir().filePath("teams.dat"));
    mode = preferences.value("mode", usedTeams ? 1 : 0).toInt() == 1 ? 1 : 0;
    if (!available(mode) && available(1 - mode))
        mode = 1 - mode;
    const auto savedWorkers = preferences.value("workers", 18).toInt();
    if (savedWorkers >= 9 && savedWorkers <= 36 && savedWorkers % 9 == 0)
        workers = savedWorkers;
    if (preferences.value("transport") == "udp")
        transport = "udp";
    apps = preferences.value("apps").toStringList();
    loadRules();
    deadline.setSingleShot(true);
    connect(&deadline, &QTimer::timeout, this, [this] {
        closeWorker();
        stop(state == "connected" || state == "stopping"
                     ? tr("Сетевой модуль перестал отвечать.")
                     : tr("Не удалось подключиться вовремя. Проверьте интернет и повторите попытку."));
    });
}

bool Client::connectWorker(const QString &name, quint32 pid)
{
    if (!pid)
        return false;
    auto *socket = new QLocalSocket(this);
    socket->connectToServer(name);
    ULONG serverPid = 0;
    if (!socket->waitForConnected(1500)
        || !GetNamedPipeServerProcessId(reinterpret_cast<HANDLE>(socket->socketDescriptor()), &serverPid)
        || serverPid != pid) {
        delete socket;
        return false;
    }
    channel = socket;
    connect(socket, &QLocalSocket::readyRead, this, &Client::receive);
    connect(socket, &QLocalSocket::disconnected, this, [this] {
        receive();
        closeWorker();
        if (state == "starting" || state == "connected" || state == "recovering")
            stop(tr("Служба VPN недоступна. Закройте другие сеансы Moschata или восстановите установку."));
        else if (state == "stopping")
            stop();
    });
    return true;
}

Client::~Client()
{
    closeWorker();
    stop();
}

bool Client::active() const
{
    const auto expiry = data["expires"].toInteger();
    return data["active"].toBool() && (expiry <= 0 || expiry > QDateTime::currentSecsSinceEpoch());
}

bool Client::available(int i) const
{
    return active() && !data[key(i)].toObject().isEmpty();
}

QVariantMap Client::view() const
{
    return { { "saved", !data.isEmpty() },
             { "state", state },
             { "message", message },
             { "progress", progress },
             { "mode", mode },
             { "workers", workers },
             { "streams", streams },
             { "transport", transport },
             { "autoUpdate", preferences.value("autoUpdate", true).toBool() },
             { "updating", updating },
             { "updateText", updateText },
             { "updateReady", !nextHash.isEmpty() && !updating },
             { "active", active() },
             { "offerRelay", offerRelay && mode == 0 && available(1) },
             { "down", volume(down) + tr("/с") },
             { "up", volume(up) + tr("/с") },
             { "lastFailure", lastFailure },
             { "retry", retry },
             { "duration",
               QString("%1:%2:%3")
                       .arg(elapsed / 3600, 2, 10, QChar('0'))
                       .arg(elapsed / 60 % 60, 2, 10, QChar('0'))
                       .arg(elapsed % 60, 2, 10, QChar('0')) },
             { "received", volume(received) },
             { "sent", volume(sent) },
             { "split", preferences.value("split", true).toBool() },
             { "apps", apps },
             { "sites", sites },
             { "groups", presetRows },
             { "siteCount", activeSites.size() },
             { "programCount", preferences.value("split", true).toBool() ? programs.size() + apps.size() : 0 },
             { "reconnect", preferences.value("reconnect", true).toBool() },
             { "toTray", preferences.value("toTray", true).toBool() },
             { "trayAvailable", trayAvailable },
             { "startup", startup },
             { "optionError", optionError },
             { "direct", available(0) },
             { "relay", available(1) },
             { "label", data["label"].toString() },
             { "description", active() ? data["description"].toString() : tr("Подписка неактивна") },
             { "name", data[key(mode)].toObject()["name"].toString() },
             { "updated",
               QDateTime::fromSecsSinceEpoch(data["updated"].toInteger()).toLocalTime().toString("dd.MM · HH:mm") } };
}

bool Client::accept(const QString &url, const QByteArray &body)
{
    const auto root = QJsonDocument::fromJson(body).object();
    if (!root["servers"].isArray() || !root["profiles"].isArray() || !root["is_active"].isBool())
        return false;
    const bool enabled = root["is_active"].toBool() && !root["is_expired"].toBool() && !root["is_blocked"].toBool();
    QJsonObject next { { "url", url },
                       { "label", root["deviceLabel"].toString() },
                       { "description", root["description"].toString() },
                       { "active", enabled },
                       { "expires", root["expiresTimestamp"] },
                       { "updated", QDateTime::currentSecsSinceEpoch() } };
    QJsonArray check;
    if (enabled) {
        const auto servers = root["servers"].toArray();
        if (!servers.isEmpty()) {
            const auto s = servers.first().toObject();
            const QJsonObject direct { { "config", s["config"] }, { "name", s["name"] } };
            next["direct"] = direct;
            check.append(direct);
        }
        for (auto value : root["profiles"].toArray()) {
            auto p = value.toObject();
            if (p["type"].toString() != "qwdtt")
                continue;
            auto id = data["id"].toString();
            if (id.isEmpty()) {
                QSettings device(file + ".device", QSettings::IniFormat);
                id = device.value("deviceId").toString();
                if (id.isEmpty()) {
                    id = QUuid::createUuid().toString(QUuid::WithoutBraces);
                    device.setValue("deviceId", id);
                }
            }
            next["id"] = id;
            const QJsonObject relay {
                { "peer", p["peer"] }, { "password", p["password"] }, { "name", p["name"] }, { "deviceID", id }
            };
            next["relay"] = relay;
            check.append(relay);
            break;
        }
        if (check.isEmpty() || !validate(check))
            return false;
    }
    if (!next.contains("id") && data.contains("id"))
        next["id"] = data["id"];
    auto bytes = protect(QJsonDocument(next).toJson(QJsonDocument::Compact), true);
    QSaveFile f(file);
    if (bytes.isEmpty() || !f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size() || !f.commit())
        return false;
    data = next;
    return true;
}

QString Client::report() const
{
    return QStringList {
        QString("Moschata VPN %1 · %2").arg(QCoreApplication::applicationVersion(), QSysInfo::prettyProductName()),
        tr("Режим — %1").arg(mode ? "VK Teams" : "AmneziaWG"),
        tr("Состояние — %1").arg(state),
        tr("Обход — %1, активных потоков %2 из %3").arg(transport.toUpper()).arg(streams).arg(workers),
        tr("Подписка — %1")
                .arg(data.isEmpty()     ? tr("нет")
                             : active() ? tr("активна")
                                        : tr("неактивна")),
        tr("Правил для сайтов — %1, для программ — %2").arg(activeSites.size()).arg(view()["programCount"].toInt()),
        tr("Последний сбой — %1").arg(lastFailure.isEmpty() ? tr("нет") : lastFailure)
    }
            .join("\n");
}

void Client::copyReport() const
{
    QGuiApplication::clipboard()->setText(report());
}

void Client::discardMessage()
{
    if (state != "idle")
        return;
    message.clear();
    offerRelay = false;
    emit changed();
}

void Client::refresh(QString url)
{
    if (state != "idle")
        return;
    url = url.trimmed();
    if (url.isEmpty())
        url = data["url"].toString();
    if (!url.isEmpty())
        request(url, false);
}

void Client::request(const QString &url, bool connecting)
{
    offerRelay = false;
    auto address = QUrl(url, QUrl::StrictMode);
    if (address.scheme() == "sub")
        address.setScheme("https");
    if (!address.isValid() || address.scheme() != "https" || address.host().isEmpty() || !address.userInfo().isEmpty()) {
        message = tr("Нужна HTTPS-ссылка подписки из бота.");
        emit changed();
        return;
    }
    state = connecting ? "preparing" : "sync";
    message.clear();
    emit changed();
    QNetworkRequest req(address);
    req.setTransferTimeout(8000);
    req.setMaximumRedirectsAllowed(3);
    req.setRawHeader("Accept", "application/json");
    req.setRawHeader("Cache-Control", "no-cache");
    req.setRawHeader("User-Agent", "MoschataVPN-Windows/" + QCoreApplication::applicationVersion().toLatin1());
    req.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    auto *reply = manager.get(req);
    pending = reply;
    constexpr qint64 limit = 1024 * 1024;
    reply->setReadBufferSize(limit + 1);
    connect(reply, &QNetworkReply::readyRead, reply, [reply] {
        if (reply->bytesAvailable() > limit)
            reply->abort();
    });
    QTimer::singleShot(10000, reply, [reply] {
        if (reply->isRunning())
            reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, url, connecting] {
        reply->deleteLater();
        if (pending != reply)
            return;
        pending = nullptr;
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const bool success = reply->error() == QNetworkReply::NoError && code == 200 && reply->bytesAvailable() <= limit
                && accept(url, reply->readAll());
        state = "idle";
        if (!success) {
            const bool revoked = code == 401 || code == 403 || code == 404 || code == 410;
            if (revoked || data.isEmpty() || url != data["url"].toString()) {
                lastFailure = revoked ? tr("Ссылка отклонена") : tr("Не удалось загрузить подписку");
                message = revoked     ? tr("Ссылка недоступна. Проверьте подписку в боте.")
                        : code == 200 ? tr("В ответе нет подходящего профиля. Скопируйте персональную ссылку для ПК.")
                                      : tr("Не удалось загрузить подписку. Проверьте ссылку и сеть.");
                emit changed();
                return;
            }
            message = tr("Обновить не удалось. Используется сохранённый профиль.");
        } else {
            if (!connecting && !available(mode) && available(1 - mode))
                mode = 1 - mode;
            if (!connecting)
                emit changed();
            emit subscribed();
        }
        if (connecting && available(mode)) {
            start();
            return;
        }
        if (connecting)
            message = tr("Этот режим недоступен в текущей подписке.");
        if (connecting || !success)
            emit changed();
    });
}

void Client::setTrayAvailable(bool value)
{
    trayAvailable = value;
    emit changed();
}

void Client::selectMode(int index)
{
    if (state != "idle" || index < 0 || index > 1)
        return;
    mode = index;
    offerRelay = false;
    preferences.setValue("mode", mode);
    message.clear();
    emit changed();
}

void Client::setRelay(int count, const QString &protocol)
{
    if (state != "idle" || count < 9 || count > 36 || count % 9 || (protocol != "tcp" && protocol != "udp"))
        return;
    workers = count;
    transport = protocol;
    preferences.setValue("workers", count);
    preferences.setValue("transport", protocol);
    preferences.sync();
    optionError = preferences.status() == QSettings::NoError ? QString() : tr("Не удалось сохранить настройки обхода.");
    emit changed();
}

void Client::setOption(const QString &name, bool value)
{
    optionError.clear();
    if (name == "startup") {
        QSettings run(runKey, QSettings::NativeFormat);
        if (value)
            run.setValue(runName, startupCommand());
        else
            run.remove(runName);
        run.sync();
        startup = run.value(runName).toString() == startupCommand();
        if (run.status() != QSettings::NoError || startup != value)
            optionError = tr("Не удалось изменить автозапуск.");
    } else if (name == "autoUpdate" || name == "toTray" || (state == "idle" && (name == "reconnect" || name == "split"))) {
        preferences.setValue(name, value);
        preferences.sync();
        if (name == "split")
            loadRules();
        if (name == "autoUpdate") {
            if (value)
                checkUpdates();
            else if (updateReply) {
                auto *reply = updateReply.data();
                updateReply = nullptr;
                reply->abort();
                updateFailed({ });
            }
        }
        if (preferences.status() != QSettings::NoError)
            optionError = tr("Не удалось сохранить настройки.");
    }
    emit changed();
}

QStringList Client::windowApps() const
{
    QStringList paths;
    EnumWindows(
            [](HWND window, LPARAM param) -> BOOL {
                if (!IsWindowVisible(window) || window == GetShellWindow() || GetWindow(window, GW_OWNER)
                    || GetWindowTextLengthW(window) == 0 || (GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_TOOLWINDOW))
                    return TRUE;
                DWORD pid = 0;
                GetWindowThreadProcessId(window, &pid);
                if (!pid || pid == GetCurrentProcessId())
                    return TRUE;
                auto process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
                if (!process)
                    return TRUE;
                wchar_t buffer[1024];
                DWORD size = 1024;
                const bool ok = QueryFullProcessImageNameW(process, 0, buffer, &size);
                CloseHandle(process);
                if (!ok)
                    return TRUE;
                const auto path = QString::fromWCharArray(buffer, int(size));
                auto &result = *reinterpret_cast<QStringList *>(param);
                if (path.endsWith(".exe", Qt::CaseInsensitive) && !result.contains(path, Qt::CaseInsensitive))
                    result.append(path);
                return TRUE;
            },
            reinterpret_cast<LPARAM>(&paths));
    std::sort(paths.begin(), paths.end(), [](const auto &a, const auto &b) {
        return QFileInfo(a).fileName().compare(QFileInfo(b).fileName(), Qt::CaseInsensitive) < 0;
    });
    return paths;
}

void Client::chooseApps()
{
    if (state != "idle")
        return;
    addApps(QFileDialog::getOpenFileNames(nullptr, tr("Приложения без VPN"), QString(), tr("Программы (*.exe)")));
}

void Client::saveApps(const QStringList &paths)
{
    preferences.setValue("apps", paths);
    preferences.sync();
    if (preferences.status() == QSettings::NoError)
        apps = paths;
    else
        optionError = tr("Не удалось сохранить список приложений.");
    emit changed();
}

void Client::addApps(const QStringList &paths)
{
    if (state != "idle" || paths.isEmpty())
        return;
    auto next = apps;
    optionError.clear();
    for (const auto &path : paths) {
        const QFileInfo f(path);
        auto full = QDir::toNativeSeparators(f.canonicalFilePath());
        if (!f.isFile() || f.suffix().compare("exe", Qt::CaseInsensitive) != 0 || full.size() < 4 || full[1] != ':'
            || full.toUtf8().size() > 4096) {
            optionError = tr("Выберите .exe на локальном диске.");
            continue;
        }
        if (next.contains(full, Qt::CaseInsensitive))
            continue;
        if (next.size() >= 128) {
            optionError = tr("Можно добавить до 128 приложений.");
            break;
        }
        next.append(full);
    }
    saveApps(next);
}

void Client::removeApp(int index)
{
    if (state != "idle" || index < 0 || index >= apps.size())
        return;
    auto next = apps;
    next.removeAt(index);
    optionError.clear();
    saveApps(next);
}

void Client::toggle(int index)
{
    if (state == "sync" || state == "stopping")
        return;
    if (state != "idle") {
        if (channel && state != "preparing") {
            state = "stopping";
            progress = tr("Завершаем соединение…");
            deadline.start(20000);
            if (channel->write("stop\n") != 5) {
                closeWorker();
                stop();
                return;
            }
            emit changed();
            return;
        }
        if (!channel)
            closeWorker();
        stop();
        return;
    }
    if (index < 0 || index > 1 || data.isEmpty())
        return;
    selectMode(index);
    request(data["url"].toString(), true);
}

void Client::forget()
{
    if (state != "idle")
        return;
    if (QFile::exists(file) && !QFile::remove(file)) {
        message = tr("Не удалось удалить подписку.");
    } else {
        data = { };
        lastFailure.clear();
        offerRelay = false;
        message.clear();
        mode = 0;
    }
    emit changed();
}

void Client::sendProfile()
{
    progress = tr("Запускаем подключение…");
    const auto request = QJsonDocument(connectionProfile()).toJson(QJsonDocument::Compact) + "\n";
    if (channel->write(request) != request.size()) {
        closeWorker();
        stop(tr("Сетевой модуль не ответил. Попробуйте ещё раз."));
        return;
    }
    deadline.start(110000);
    emit changed();
}

bool Client::checkService()
{
    for (int i = 0; i < 2; ++i) {
        message.clear();
        start();
        if (!channel || !channel->waitForReadyRead(3000) || message != tr("Сервер вернул неподходящий профиль."))
            return false;
    }
    return true;
}

void Client::start()
{
    state = "starting";
    if (channel && channel->state() == QLocalSocket::ConnectedState) {
        sendProfile();
        return;
    }
    closeWorker();
    progress = tr("Подключаемся к службе VPN…");
    emit changed();
    auto manager = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    auto service = manager ? OpenServiceW(manager, L"MoschataVPN", SERVICE_QUERY_STATUS) : nullptr;
    SERVICE_STATUS_PROCESS status { };
    DWORD size = 0;
    const bool running = service
            && QueryServiceStatusEx(service, SC_STATUS_PROCESS_INFO, reinterpret_cast<LPBYTE>(&status), sizeof(status),
                                    &size)
            && status.dwCurrentState == SERVICE_RUNNING;
    if (service)
        CloseServiceHandle(service);
    if (manager)
        CloseServiceHandle(manager);
    if (!running || !connectWorker(QStringLiteral("MoschataVPN.v1"), status.dwProcessId)) {
        stop(tr("Не удалось связаться со службой VPN. Перезапустите компьютер или восстановите установку Moschata."));
        return;
    }
    sendProfile();
}

void Client::receive()
{
    while (channel && channel->canReadLine()) {
        const auto line = channel->readLine().trimmed();
        if (line.startsWith("ended ")) {
            if (state == "stopping" || line == "ended stopped")
                stop();
            else
                handleEvent(line.mid(6));
        } else if (state != "stopping") {
            handleEvent(line);
        }
    }
}

void Client::handleEvent(const QByteArray &code)
{
    if (code.startsWith("streams ")) {
        if (state == "connected" && mode == 1)
            streams = std::clamp(code.mid(8).toInt(), 0, workers);
        return;
    }
    if (code.startsWith("stats ") && state == "connected") {
        const auto parts = code.split(' ');
        if (parts.size() != 4)
            return;
        const auto seconds = parts[1].toLongLong();
        const auto rx = parts[2].toULongLong();
        const auto tx = parts[3].toULongLong();
        const auto delta = seconds - elapsed;
        down = delta > 0 && rx >= received ? (rx - received) / delta : 0;
        up = delta > 0 && tx >= sent ? (tx - sent) / delta : 0;
        elapsed = seconds;
        received = rx;
        sent = tx;
        deadline.start(45000);
        emit changed();
        return;
    }
    if (code.startsWith("retry ")) {
        streams = 0;
        state = "recovering";
        retry = code.mid(6).toInt();
        progress = tr("Ждём сеть для повторного подключения…");
        deadline.start(140000);
        emit changed();
        return;
    }
    const QHash<QByteArray, QString> steps {
        { "step_teams", tr("Подключаемся к VK Teams…") },
        { "step_relay", tr("Ищем доступное соединение…") },
        { "step_config", tr("Ждём ответ сервера…") },
        { "step_next", tr("Пробуем другой канал…") },
        { "step_adapter", mode ? tr("Ответ получен. Включаем VPN…") : tr("Включаем сетевой адаптер…") },
        { "step_handshake", tr("Проверяем соединение…") },
        { "step_routes", tr("Почти готово. Завершаем настройку…") }
    };
    if (steps.contains(code)) {
        progress = steps.value(code);
        emit changed();
        return;
    }
    if (code == "connected") {
        deadline.start(45000);
        elapsed = received = sent = down = up = 0;
        retry = 0;
        state = "connected";
        emit changed();
        return;
    }
    const QHash<QByteArray, QString> errors {
        { "network", tr("Изменилась сеть. Подключитесь снова.") },
        { "split", tr("Не удалось включить исключения.") },
        { "expired", tr("Срок подписки истёк.") },
        { "teams", tr("VK Teams не ответил. Проверьте интернет и попробуйте ещё раз.") },
        { "relay_socket", tr("Не удалось открыть локальный канал обхода.") },
        { "relay_timeout", tr("Обход не подключился. Сервер не ответил за 80 секунд. Попробуйте ещё раз.") },
        { "device", tr("Обход привязан к другому устройству. Проверьте устройство в боте.") },
        { "access", tr("Сервер отклонил доступ к обходу.") },
        { "profile", tr("Сервер вернул неподходящий профиль.") },
        { "adapter", tr("Не удалось запустить адаптер Wintun.") },
        { "routes", tr("Не удалось настроить маршруты Windows.") },
        { "dns", tr("Не удалось настроить DNS.") },
        { "timeout", tr("Связь с VPN не установлена. Попробуйте ещё раз.") },
        { "relay", tr("Обход не подключился. Проверьте интернет и повторите попытку.") }
    };
    offerRelay = code == "timeout" && mode == 0 && available(1);
    stop(offerRelay ? tr("Сервер не ответил. Можно подключиться через VK Teams.")
                    : errors.value(code, tr("Ошибка подключения.")));
}

void Client::closeWorker()
{
    if (channel) {
        channel->disconnect(this);
        channel->abort();
        channel->deleteLater();
        channel = nullptr;
    }
}

void Client::stop(const QString &reason)
{
    deadline.stop();
    if (pending) {
        auto *reply = pending.data();
        pending = nullptr;
        reply->abort();
    }
    state = "idle";
    progress.clear();
    streams = 0;
    retry = 0;
    elapsed = received = sent = down = up = 0;
    if (!reason.isEmpty())
        lastFailure = (mode ? QString("VK Teams") : QString("AmneziaWG")) + " · " + reason;
    message = reason;
    emit changed();
}
