#include "client.h"
#include <QApplication>
#include <QDir>
#include <QFontDatabase>
#include <QIcon>
#include <QLockFile>
#include <QMenu>
#include <QMessageBox>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QSystemTrayIcon>
#include <QTemporaryDir>
#include <QWinEventNotifier>
#include <windows.h>

int main(int argc, char **argv)
{
    qputenv("QT_QUICK_CONTROLS_STYLE", "Basic");
    QApplication app(argc, argv);
    app.setOrganizationName("Moschata");
    app.setApplicationName("Moschata VPN");
    app.setApplicationVersion("1.4.1");
    app.setWindowIcon(QIcon(":/ui/qml/moschata.png"));
    QFontDatabase::addApplicationFont(":/fonts/pt-root-ui_vf.ttf");
    if (app.arguments().contains("--check-service")) {
        QTemporaryDir probe;
        if (!probe.isValid())
            return 2;
        Client test(probe.filePath("sample"));
        return test.checkService() ? 0 : 1;
    }
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    QDir().mkpath(folder);
    QLockFile lock(folder + "/instance.lock");
    lock.setStaleLockTime(0);
    const bool background = app.arguments().contains("--tray");
    const auto activation = CreateEventW(nullptr, FALSE, FALSE, L"Local\\MoschataVPN.Show");
    const bool running = activation && GetLastError() == ERROR_ALREADY_EXISTS;
    if (!lock.tryLock()) {
        qint64 pid = 0;
        if (!background && running && lock.getLockInfo(&pid, nullptr, nullptr)) {
            AllowSetForegroundWindow(DWORD(pid));
            SetEvent(activation);
        } else if (!background) {
            QMessageBox::information(
                    nullptr, app.applicationName(),
                    lock.error() == QLockFile::LockFailedError
                            ? app.translate(
                                      "Startup", "Уже запущена другая версия Moschata VPN. Закройте её и откройте эту версию снова.")
                            : app.translate("Startup", "Не удалось открыть папку настроек Moschata VPN."));
        }
        if (activation)
            CloseHandle(activation);
        return 0;
    }
    Client client(folder + "/subscription.dat");
    QQmlApplicationEngine engine;
    engine.addImportPath("qrc:/ui/qml/Modules");
    engine.rootContext()->setContextProperty("Moschata", &client);
    engine.rootContext()->setContextProperty("LanguageUiController", &client);
    const bool trayAvailable = QSystemTrayIcon::isSystemTrayAvailable();
    client.setTrayAvailable(trayAvailable);
    engine.load(QUrl("qrc:/ui/qml/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    auto show = [window]() {
        if (window->visibility() == QWindow::Minimized)
            window->showNormal();
        else
            window->show();
        window->raise();
        window->requestActivate();
    };
    QWinEventNotifier notifier;
    if (activation) {
        notifier.setHandle(activation);
        notifier.setEnabled(true);
        QObject::connect(&notifier, &QWinEventNotifier::activated, window, show);
    }
    QMenu menu;
    QSystemTrayIcon tray(app.windowIcon());
    if (trayAvailable) {
        auto *open = menu.addAction(app.translate("Tray", "Открыть Moschata VPN"), window, show);
        menu.setDefaultAction(open);
        auto *toggle = menu.addAction(QString());
        QObject::connect(toggle, &QAction::triggered, &client, [&]() { client.toggle(client.view()["mode"].toInt()); });
        menu.addSeparator();
        menu.addAction(app.translate("Tray", "Отключить VPN и выйти"), &app, [] { QCoreApplication::exit(); });
        tray.setContextMenu(&menu);
        QObject::connect(&tray, &QSystemTrayIcon::activated, window, [show](QSystemTrayIcon::ActivationReason reason) {
            if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick)
                show();
        });
        QObject::connect(&tray, &QSystemTrayIcon::messageClicked, window, show);
        auto update = [&, toggle, previous = QString()]() mutable {
            const auto v = client.view();
            const auto state = v["state"].toString();
            if (state == previous && state == "connected")
                return;
            const bool idle = state == "idle" || state == "sync";
            const bool online = state == "connected";
            const bool relay = v["mode"].toInt() == 1;
            const auto mode =
                    relay ? app.translate("Tray", "Обход через VK Teams") : app.translate("Tray", "Обычный VPN");
            const auto status = online      ? mode
                    : idle                  ? app.translate("Tray", "VPN выключен")
                    : state == "stopping"   ? app.translate("Tray", "Отключаем VPN…")
                    : state == "recovering" ? app.translate("Tray", "Восстанавливаем соединение")
                                            : app.translate("Tray", "Подключаемся…");
            tray.setToolTip(app.applicationName() + " · " + status);
            toggle->setText(state == "stopping" ? status
                                    : online    ? app.translate("Tray", "Отключить VPN")
                                    : idle      ? app.translate("Tray", "Подключить · ") + mode
                                                : app.translate("Tray", "Отменить подключение"));
            toggle->setEnabled(state != "stopping" && state != "sync"
                               && (!idle || v[relay ? "relay" : "direct"].toBool()));
            if (state != previous && !window->isVisible() && !previous.isEmpty()) {
                if (online)
                    tray.showMessage(app.applicationName(), app.translate("Tray", "Подключено · ") + mode,
                                     QSystemTrayIcon::Information);
                if (state == "recovering")
                    tray.showMessage(
                            app.applicationName(),
                            app.translate("Tray", "Связь потеряна. Во время восстановления трафик может идти без VPN."),
                            QSystemTrayIcon::Warning);
                if (state == "idle" && !v["message"].toString().isEmpty())
                    tray.showMessage(app.applicationName(), v["message"].toString(), QSystemTrayIcon::Warning);
            }
            previous = state;
        };
        QObject::connect(&client, &Client::changed, &tray, update);
        update();
        tray.show();
    }
    if (!background || !trayAvailable || !client.view()["saved"].toBool())
        show();
    client.scheduleUpdates();
    client.refresh();
    const int result = app.exec();
    notifier.setEnabled(false);
    client.finishUpdates();
    if (activation)
        CloseHandle(activation);
    return result;
}
