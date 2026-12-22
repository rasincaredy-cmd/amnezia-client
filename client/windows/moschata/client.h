#pragma once
#include <QJsonObject>
#include <QLocalSocket>
#include <QNetworkAccessManager>
#include <QPointer>
#include <QSettings>
#include <QTimer>
#include <QVariantMap>

class Client : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantMap view READ view NOTIFY changed)
public:
    explicit Client(const QString &path, QObject *parent = nullptr);
    ~Client() override;
    bool checkService();
    QVariantMap view() const;
    Q_INVOKABLE int getLineHeightAppend() const
    {
        return 0;
    }
    Q_INVOKABLE void refresh(QString url = { });
    Q_INVOKABLE void toggle(int mode);
    Q_INVOKABLE void forget();
    Q_INVOKABLE void selectMode(int index);
    Q_INVOKABLE void setOption(const QString &name, bool value);
    Q_INVOKABLE void removeApp(int index);
    Q_INVOKABLE void chooseApps();
    Q_INVOKABLE bool addSite(QString input);
    Q_INVOKABLE void removeSite(int index);
    Q_INVOKABLE void setGroup(const QString &key, bool enabled);
    Q_INVOKABLE void copyReport() const;
    Q_INVOKABLE void discardMessage();
    Q_INVOKABLE void addApps(const QStringList &paths);
    Q_INVOKABLE QStringList windowApps() const;
    void setTrayAvailable(bool value);
    Q_INVOKABLE void setRelay(int workers, const QString &transport);
    Q_INVOKABLE void checkUpdates();
    Q_INVOKABLE void installUpdate();
    void scheduleUpdates();
    void finishUpdates();
signals:
    void changed();
    void subscribed();

private:
    friend class ClientTest;
    void request(const QString &url, bool connecting);
    bool accept(const QString &url, const QByteArray &body);
    bool available(int index) const;
    bool active() const;
    void start();
    bool connectWorker(const QString &name, quint32 pid);
    void closeWorker();
    void sendProfile();
    void stop(const QString &reason = { });
    void receive();
    void handleEvent(const QByteArray &code);
    void saveApps(const QStringList &paths);
    void loadRules();
    void saveRule(const QString &key, const QVariant &value);
    QJsonObject connectionProfile() const;
    QStringList sites;
    QStringList activeSites;
    QStringList programs;
    QVariantList presetRows;
    QSettings preferences;
    bool trayAvailable = false;
    bool startup = false;
    QString optionError;
    int workers = 18;
    int streams = 0;
    QString transport = "tcp";
    bool updating = false;
    bool installing = false;
    QString updateText;
    QString nextVersion;
    QByteArray nextHash;
    QPointer<QNetworkReply> updateReply;
    void fetchUpdate(const QString &resource, qint64 size);
    void updateFailed(const QString &reason);
    void processManifest(const QByteArray &bytes);
    bool launchUpdate();
    QString packagePath() const;
    QStringList apps;
    qint64 elapsed = 0;
    quint64 received = 0;
    quint64 sent = 0;
    quint64 down = 0;
    quint64 up = 0;
    bool offerRelay = false;
    QString lastFailure;
    QString report() const;
    int retry = 0;
    QString file;
    QJsonObject data;
    QString message;
    QString progress;
    QString state = "idle";
    int mode = 0;
    QNetworkAccessManager manager;
    QPointer<QNetworkReply> pending;
    QPointer<QLocalSocket> channel;
    QTimer deadline;
};
