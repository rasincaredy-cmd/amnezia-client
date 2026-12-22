#include "client.h"
#include <QFile>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocalServer>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QTest>
#include <QUuid>
#include <windows.h>

class ClientTest : public QObject
{
    Q_OBJECT
    QByteArray payload(QString host, bool enabled = true)
    {
        const auto raw =
                QString("[Interface]\nPrivateKey = %1\nAddress = 192.0.2.2/32\nDNS = 192.0.2.1\n[Peer]\nPublicKey = "
                        "%2\nAllowedIPs = 0.0.0.0/0, ::/0\nEndpoint = %3:1234\nPersistentKeepalive = 25")
                        .arg(QString::fromLatin1(QByteArray(32, 'a').toBase64()),
                             QString::fromLatin1(QByteArray(32, 'b').toBase64()), host);
        QJsonObject direct { { "config", raw }, { "name", "Test" } };
        QJsonObject relay {
            { "type", "qwdtt" }, { "name", "Backup" }, { "password", "fixture" }, { "peer", host + ":2222" }
        };
        return QJsonDocument(QJsonObject { { "is_active", enabled },
                                           { "description", "Действует до 31.12.2026" },
                                           { "deviceLabel", "Домашний ПК" },
                                           { "servers", QJsonArray { direct } },
                                           { "profiles", QJsonArray { relay } } })
                .toJson();
    }
private slots:
    void screens()
    {
        QTemporaryDir dir;
        Client c(dir.filePath("data"));
        QCoreApplication::setApplicationVersion("1.4.2");
        QFontDatabase::addApplicationFont(":/fonts/pt-root-ui_vf.ttf");
        QQmlApplicationEngine engine;
        engine.addImportPath("qrc:/ui/qml/Modules");
        engine.rootContext()->setContextProperty("Moschata", &c);
        engine.rootContext()->setContextProperty("LanguageUiController", &c);
        engine.load(QUrl("qrc:/ui/qml/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto w = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(w);
        w->show();
        auto click = [w](const QString &name) {
            std::function<QQuickItem *(QQuickItem *)> find = [&](QQuickItem *parent) -> QQuickItem * {
                if (parent->objectName() == name)
                    return parent;
                for (auto *child : parent->childItems()) {
                    if (auto *match = find(child))
                        return match;
                }
                return nullptr;
            };
            auto *item = find(w->contentItem());
            if (!item || !item->isVisible() || !item->isEnabled())
                return false;
            QTest::mouseClick(w, Qt::LeftButton, Qt::NoModifier,
                              item->mapToScene(item->boundingRect().center()).toPoint());
            return true;
        };
        QTest::qWait(250);
        QVERIFY(w->property("setup").toBool());
        QVERIFY(w->grabWindow().save("welcome.png"));
        QVERIFY(c.accept("https://example.invalid/test", payload("192.0.2.5")));
        emit c.changed();
        emit c.subscribed();
        QTest::qWait(200);
        QVERIFY(!w->property("setup").toBool());
        QVERIFY(w->grabWindow().save("home.png"));
        QVERIFY(click("mode1"));
        QCOMPARE(c.mode, 1);
        QTest::qWait(150);
        QVERIFY(w->grabWindow().save("relay.png"));
        c.setTrayAvailable(true);
        c.addApps({ QCoreApplication::applicationFilePath() });
        QVERIFY(click("nav1"));
        QCOMPARE(w->property("page").toInt(), 1);
        QTest::qWait(200);
        QVERIFY(w->grabWindow().save("options.png"));
        auto *split = w->findChild<QObject *>("splitSwitch");
        QVERIFY(split);
        QVERIFY(split->property("checked").toBool());
        auto *switcher = split->property("switcher").value<QQuickItem *>();
        QVERIFY(switcher);
        const auto point = switcher->mapToScene(switcher->boundingRect().center()).toPoint();
        QTest::mouseClick(w, Qt::LeftButton, Qt::NoModifier, point);
        QTRY_VERIFY(!c.view()["split"].toBool());
        QTest::mouseClick(w, Qt::LeftButton, Qt::NoModifier, point);
        QTRY_VERIFY(c.view()["split"].toBool());
        auto *tabs = w->findChild<QObject *>("ruleTabs");
        QVERIFY(tabs);
        QTest::qWait(160);
        QVERIFY(click("group0"));
        QTest::qWait(150);
        QVERIFY(w->grabWindow().save("groups.png"));
        tabs->setProperty("currentIndex", 1);
        auto *entry = w->findChild<QObject *>("siteInput");
        QVERIFY(entry);
        auto *input = entry->property("textField").value<QObject *>();
        QVERIFY(input);
        input->setProperty("text", "https://www.example.org/page");
        QTest::qWait(100);
        QVERIFY(click("addSite"));
        QCOMPARE(c.sites, QStringList { "www.example.org" });
        QTest::qWait(100);
        QVERIFY(w->grabWindow().save("sites.png"));
        tabs->setProperty("currentIndex", 2);
        QTest::qWait(120);
        QVERIFY(click("windowPicker"));
        QTRY_VERIFY(w->property("picking").toBool());
        QTest::keyClick(w, Qt::Key_Escape);
        QTRY_VERIFY(!w->property("picking").toBool());
        w->resize(450, 552);
        QTest::qWait(150);
        QVERIFY(w->grabWindow().save("compact.png"));
        QVERIFY(click("nav3"));
        QCOMPARE(w->property("page").toInt(), 3);
        QTest::qWait(100);
        QVERIFY(w->grabWindow().save("smallhelp.png"));
        QVERIFY(click("nav2"));
        QCOMPARE(w->property("page").toInt(), 2);
        QTest::qWait(100);
        QVERIFY(w->grabWindow().save("smallsettings.png"));
        QVERIFY(click("nav0"));
        QCOMPARE(w->property("page").toInt(), 0);
        QTest::qWait(150);
        QVERIFY(w->grabWindow().save("smallhome.png"));
        QVERIFY(click("relaySettings"));
        QTRY_COMPARE(w->property("page").toInt(), 2);
        QTest::qWait(100);
        QVERIFY(w->grabWindow().save("smallbypass.png"));
        auto choose = [&](QString name, double position) {
            auto *item = w->findChild<QQuickItem *>(name);
            QVERIFY(item && item->isVisible());
            QTest::mouseClick(w, Qt::LeftButton, Qt::NoModifier,
                              item->mapToScene(QPointF(item->width() * position, item->height() / 2)).toPoint());
        };
        choose("workerChoices", 0.625);
        QCOMPARE(c.workers, 27);
        choose("transportChoices", 0.75);
        QCOMPARE(c.transport, QString("udp"));
        choose("settingsTabs", 0.85);
        QTest::qWait(120);
        QVERIFY(w->grabWindow().save("smallupdates.png"));
        QVERIFY(click("nav0"));
        w->resize(864, 592);
        c.state = "starting";
        c.handleEvent("step_next");
        QTest::qWait(150);
        QVERIFY(w->grabWindow().save("waiting.png"));
        c.handleEvent("connected");
        c.handleEvent("streams 19");
        c.handleEvent("stats 7383 9387703 1125");
        c.handleEvent("stats 7384 10527703 2525");
        auto *landscape = w->findChild<QQuickItem *>("onlineLandscape");
        QVERIFY(landscape);
        QTRY_VERIFY_WITH_TIMEOUT(landscape->opacity() > 0 && landscape->opacity() < 1, 400);
        QTest::qWait(180);
        QVERIFY(w->grabWindow().save("transition.png"));
        QTRY_COMPARE_WITH_TIMEOUT(landscape->opacity(), 1.0, 1000);
        QTest::qWait(50);
        QVERIFY(w->grabWindow().save("connected.png"));
        c.handleEvent("retry 2");
        QTRY_COMPARE_WITH_TIMEOUT(landscape->opacity(), 0.0, 1000);
        QVERIFY(w->grabWindow().save("recover.png"));
        c.stop();
        c.selectMode(0);
        c.handleEvent("timeout");
        QVERIFY(c.view()["offerRelay"].toBool());
        QVERIFY(!c.report().contains("192.0.2.") && !c.report().contains("example.invalid")
                && !c.report().contains("Домашний ПК"));
        QTest::qWait(100);
        QVERIFY(w->grabWindow().save("failure.png"));
        QVERIFY(click("connectButton"));
        QCOMPARE(c.mode, 1);
        QCOMPARE(c.state, QString("preparing"));
        QVERIFY(click("connectButton"));
        QCOMPARE(c.state, QString("idle"));
        QVERIFY(click("nav4"));
        QCOMPARE(w->property("page").toInt(), 4);
        QTest::qWait(200);
        QVERIFY(w->grabWindow().save("manage.png"));
        QVERIFY(click("replaceButton"));
        QTest::qWait(120);
        QVERIFY(w->grabWindow().save("replace.png"));
        QTest::keyClick(w, Qt::Key_Escape);
        QTest::qWait(100);
        QVERIFY(click("removeButton"));
        QTest::qWait(120);
        QVERIFY(click("removeButton"));
        QTRY_VERIFY(w->property("setup").toBool());
        w->resize(450, 552);
        QTest::qWait(150);
        QVERIFY(w->grabWindow().save("smallwelcome.png"));
        w->close();
        QTRY_VERIFY(!w->isVisible());
        w->show();
        QTRY_VERIFY(w->isVisible());
    }

    void updateManifest()
    {
        const auto oldVersion = QCoreApplication::applicationVersion();
        QCoreApplication::setApplicationVersion("1.4.2");
        QTemporaryDir dir;
        Client c(dir.filePath("data"));
        QByteArray payload =
                R"({"version":"1.4.0","size":37851594,"sha256":"1d546876127c6dc6555650de82ea8248487e059595ce4ec5afcc028a6d75d07c","revision":"14f64c54d2a610df8bf8af061f8fbc69d7430681","signature":"0Mx8oJnW3SFSZburjd2Vm8uQvWN+d0z2gYFZ7BmHzVcfI/N3RGShOvlAI3Xg/j8f63unUJYA8E19XoMf0MERBg=="})";
        c.processManifest(payload);
        QCOMPARE(c.updateText, Client::tr("Установлена последняя версия."));
        c.processManifest(payload.replace("1.4.0", "9.4.0"));
        QCOMPARE(c.updateText, Client::tr("Не удалось подтвердить подлинность обновления."));
        QVERIFY(c.nextHash.isEmpty());
        c.nextHash = QByteArray(32, 'z');
        QFile bad(c.packagePath());
        QVERIFY(bad.open(QIODevice::WriteOnly));
        bad.write("broken");
        bad.close();
        QVERIFY(!c.launchUpdate());
        QVERIFY(c.nextHash.isEmpty());
        QCoreApplication::setApplicationVersion(oldVersion);
    }
    void relaySettings()
    {
        QTemporaryDir dir;
        auto path = dir.filePath("data");
        Client c(path);
        QCOMPARE(c.workers, 18);
        c.setRelay(36, "udp");
        c.setRelay(37, "tcp");
        c.setRelay(9, "bad");
        Client next(path);
        next.mode = 1;
        QCOMPARE(next.connectionProfile()["workers"].toInt(), 36);
        QCOMPARE(next.connectionProfile()["transport"].toString(), QString("udp"));
        next.handleEvent("connected");
        next.handleEvent("streams 28");
        next.setRelay(9, "tcp");
        QCOMPARE(next.workers, 36);
        QCOMPARE(next.streams, 28);
        next.stop();
        QCOMPARE(next.streams, 0);
        next.mode = 0;
        QVERIFY(!next.connectionProfile().contains("workers"));
    }

    void siteRules()
    {
        QTemporaryDir dir;
        const auto path = dir.filePath("data");
        Client c(path);
        QVERIFY(c.activeSites.contains("gosuslugi.ru"));
        QVERIFY(c.programs.contains("vkteams.exe"));
        QCOMPARE(c.activeSites.size(), 226);
        QVERIFY(c.activeSites.contains("nalog.gov.ru"));
        QVERIFY(c.activeSites.contains("gortransperm.ru"));
        QCOMPARE(c.programs.size(), 30);
        QVERIFY(c.activeSites.contains("domclick.ru"));
        QVERIFY(c.activeSites.contains("vkusvill.ru"));
        QVERIFY(c.activeSites.contains(QString::fromLatin1(QUrl::toAce("мвд.рф"))));
        QVERIFY(!c.activeSites.contains("ru"));
        QVERIFY(!c.programs.contains("browser.exe"));
        QVERIFY(!c.programs.contains("chrome.exe"));
        QVERIFY(c.accept("https://example.invalid/test", payload("192.0.2.5")));
        QProcess verifier;
        verifier.start(QCoreApplication::applicationDirPath() + "/MoschataTunnel.exe", { "--check" });
        QVERIFY(verifier.waitForStarted());
        verifier.write(QJsonDocument(QJsonArray { c.connectionProfile() }).toJson());
        verifier.closeWriteChannel();
        QVERIFY(verifier.waitForFinished());
        QCOMPARE(verifier.exitCode(), 0);
        QVERIFY(c.addSite("Пример.рф"));
        QVERIFY(c.sites.first().startsWith("xn--"));
        QVERIFY(!c.addSite("https://user:pass@example.org/"));
        QVERIFY(!c.addSite("https://127.0.0.1"));
        QVERIFY(!c.addSite("ru"));
        QVERIFY(c.addSite("*.EXAMPLE.ORG."));
        QVERIFY(!c.addSite("example.org"));
        c.setGroup("public", false);
        QVERIFY(!c.activeSites.contains("gosuslugi.ru"));
        Client reopened(path);
        QVERIFY(!reopened.activeSites.contains("gosuslugi.ru"));
        QVERIFY(reopened.connectionProfile()["domains"].toArray().contains("example.org"));
        reopened.setOption("split", false);
        QVERIFY(!reopened.connectionProfile().contains("domains"));
        reopened.setOption("split", true);
        reopened.removeSite(1);
        QVERIFY(!reopened.activeSites.contains("example.org"));
        QVERIFY(!reopened.report().contains("example.org"));
    }

    void options()
    {
        QTemporaryDir dir;
        const auto file = dir.filePath("data");
        {
            Client c(file);
            QVERIFY(c.accept("https://example.invalid/test", payload("192.0.2.5")));
            c.selectMode(1);
            c.addApps({ QCoreApplication::applicationFilePath(), QCoreApplication::applicationFilePath() });
            QCOMPARE(c.apps.size(), 1);
            c.setOption("reconnect", false);
            c.setOption("toTray", false);
            c.setOption("split", false);
            c.addApps({ file });
            QVERIFY(!c.optionError.isEmpty());
        }
        Client c(file);
        QCOMPARE(c.mode, 1);
        QCOMPARE(c.apps.size(), 1);
        for (const auto key : { "toTray", "split", "reconnect" })
            QVERIFY(!c.view()[key].toBool());
        c.handleEvent("connected");
        c.removeApp(0);
        QCOMPARE(c.apps.size(), 1);
        c.handleEvent("stats 3665 1048576 1024");
        QCOMPARE(c.view()["duration"].toString(), QString("01:01:05"));
        c.handleEvent("stats 3666 1048576 2048");
        QCOMPARE(c.view()["up"].toString(), QString("1,0 КБ/с"));
        QCOMPARE(c.view()["received"].toString(), QString("1,0 МБ"));
        c.handleEvent("retry 1");
        QCOMPARE(c.state, QString("recovering"));
        c.handleEvent("connected");
        QCOMPARE(c.view()["duration"].toString(), QString("00:00:00"));
        c.toggle(1);
        QCOMPARE(c.state, QString("idle"));
        QVERIFY(!c.deadline.isActive());
        c.removeApp(0);
        QVERIFY(c.apps.isEmpty());
    }

    void pipe()
    {
        QTemporaryDir dir;
        Client c(dir.filePath("data"));
        const auto name = "moschata-" + QUuid::createUuid().toString(QUuid::WithoutBraces);
        QLocalServer server;
        server.setSocketOptions(QLocalServer::UserAccessOption);
        QVERIFY(server.listen(name));
        QVERIFY(!c.connectWorker(name, GetCurrentProcessId() + 1));
        QTRY_VERIFY(server.hasPendingConnections());
        delete server.nextPendingConnection();
        QVERIFY(c.connectWorker(name, GetCurrentProcessId()));
        QTRY_VERIFY(server.hasPendingConnections());
        auto peer = server.nextPendingConnection();
        c.start();
        QTRY_VERIFY(peer->canReadLine());
        QVERIFY(QJsonDocument::fromJson(peer->readLine()).isObject());
        peer->write("ended profile\n");
        QTRY_COMPARE(c.message, Client::tr("Сервер вернул неподходящий профиль."));
        c.start();
        QTRY_VERIFY(peer->canReadLine());
        QVERIFY(QJsonDocument::fromJson(peer->readLine()).isObject());
        c.toggle(0);
        QCOMPARE(c.state, QString("stopping"));
        QTRY_VERIFY(peer->canReadLine());
        QCOMPARE(peer->readLine(), QByteArray("stop\n"));
        peer->write("connected\nended stopped\n");
        QTRY_COMPARE(c.state, QString("idle"));
        QVERIFY(c.message.isEmpty());
        c.closeWorker();
        QTRY_COMPARE(peer->state(), QLocalSocket::UnconnectedState);
    }
    void update()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("data");
        const QString url = "https://example.invalid/test";
        Client c(path);
        QVERIFY(c.accept(url, payload("192.0.2.5")));
        QVERIFY(c.available(0) && c.available(1));
        auto id = c.data["id"].toString();
        QVERIFY(!id.isEmpty());
        QVERIFY(c.accept(url, payload("192.0.2.6")));
        QCOMPARE(c.data["id"].toString(), id);
        QVERIFY(c.data["direct"].toObject()["config"].toString().contains("192.0.2.6:"));
        QCOMPARE(c.data["relay"].toObject()["peer"].toString(), "192.0.2.6:2222");
        QVERIFY(!c.accept(url, "<html>"));
        QVERIFY(!c.accept(url, payload("invalid")));
        QVERIFY(!c.accept(url, R"({"servers":[],"profiles":[],"is_active":true})"));
        QFile f(path);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const auto bytes = f.readAll();
        QVERIFY(!bytes.contains("fixture") && !bytes.contains("192.0.2.") && !bytes.contains("example.invalid"));
        f.close();
        Client restored(path);
        QCOMPARE(restored.data, c.data);
        QCOMPARE(restored.state, "idle");
        QVERIFY(restored.accept(url, payload("192.0.2.6", false)));
        QVERIFY(!restored.available(0) && !restored.available(1));
        restored.forget();
        QVERIFY(!QFile::exists(path));
        QVERIFY(restored.accept(url, payload("192.0.2.7")));
        QCOMPARE(restored.data["id"].toString(), id);
        auto onlyRelay = QJsonDocument::fromJson(payload("192.0.2.8")).object();
        onlyRelay["servers"] = QJsonArray();
        QVERIFY(restored.accept(url, QJsonDocument(onlyRelay).toJson()));
        QVERIFY(!restored.available(0) && restored.available(1));
        auto onlyDirect = QJsonDocument::fromJson(payload("192.0.2.9")).object();
        onlyDirect["profiles"] = QJsonArray();
        QVERIFY(restored.accept(url, QJsonDocument(onlyDirect).toJson()));
        QVERIFY(restored.available(0) && !restored.available(1));
        restored.refresh("http://example.invalid/");
        QCOMPARE(restored.state, "idle");
        QVERIFY(!restored.message.isEmpty());
        restored.toggle(0);
        QCOMPARE(restored.state, "preparing");
        restored.toggle(0);
        QCOMPARE(restored.state, "idle");
        QVERIFY(!restored.pending);
    }
};
QTEST_MAIN(ClientTest)
#include "test.moc"
