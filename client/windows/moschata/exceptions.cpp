#include "client.h"
#include <QHostAddress>
#include <QJsonArray>
#include <QRegularExpression>
#include <QUrl>

namespace
{
    struct Group
    {
        QString key;
        QString title;
        QStringList sites;
        QStringList programs;
    };

    QStringList domains(const QString &source)
    {
        auto result = source.split(' ', Qt::SkipEmptyParts);
        for (auto &name : result)
            name = QString::fromLatin1(QUrl::toAce(name));
        return result;
    }

    const QList<Group> &catalog()
    {
        static const QList<Group> groups {
            { "public",
              Client::tr("Госуслуги и связь"),
              domains("gosuslugi.ru mos.ru nalog.ru sfr.gov.ru pochta.ru mts.ru megafon.ru t2.ru tele2.ru beeline.ru "
                      "rostelecom.ru rt.ru motivtelecom.ru sbermobile.ru dom.ru ertelecom.ru vtbmobile.ru "
                      "nextmobile.ru "
                      "yota.ru mymts.ru nalog.gov.ru"),
              { } },
            { "money",
              Client::tr("Банки и платежи"),
              domains("alfabank.ru vtb.ru tinkoff.ru tbank.ru t-bank.ru tinkoffbank.ru sberbank.ru sber.ru "
                      "sberbank.com "
                      "gpb.ru gazprombank.ru psbank.ru rshb.ru nspk.ru sbp.ru mironline.ru cbr.ru moex.com mtsbank.ru "
                      "psb.ru domclick.ru otpbank.ru"),
              { } },
            { "social",
              Client::tr("Общение и сервисы"),
              domains("vk.ru vk.com vk.me vkvideo.ru vkuseraudio.net userapi.com vk-cdn.net vkuser.net vk.team max.ru "
                      "ok.ru okcdn.ru mail.ru mycdn.me yandex.ru yandex.net ya.ru yastatic.net dzen.ru 2gis.ru "
                      "vkplay.ru vkuservideo.net vkuserlive.net vkuserphoto.ru imgsmail.ru 2gis.com "
                      "gismeteo.ru rustore.ru"),
              { } },
            { "trade",
              Client::tr("Покупки и доставка"),
              domains("avito.ru avito.st wildberries.ru wbbasket.ru wb.ru wbstatic.net ozon.ru ozonusercontent.com "
                      "ozoncdn.com samokat.ru cdek.ru 5ka.ru kuper.ru magnit.ru megamarket.ru detmir.ru petrovich.ru "
                      "dostavista.ru dellin.ru auto.ru cian.ru edadeal.ru"),
              { } },
            { "food",
              Client::tr("Супермаркеты и еда"),
              domains("vkusvill.ru auchan.ru myspar.ru metro-cc.ru lenta.com perekrestok.ru av.ru x5.ru "
                      "vkusnoitochka.ru burgerkingrus.ru dodopizza.ru dixy.ru chizhik.club okeydostavka.ru"),
              { } },
            { "travel",
              Client::tr("Поездки и работа"),
              domains("rzd.ru aeroflot.ru pobeda.aero tutu.ru hh.ru hhcdn.ru rabota.ru taximaxim.com citydrive.ru "
                      "grandtrain.ru delimobil.ru belkacar.ru avtodor-tr.ru russianhighways.ru "
                      "mosmetro.ru gortransperm.ru go.yandex pro.yandex taximaxim.ru s7.ru aeroexpress.ru"),
              { } },
            { "media",
              Client::tr("Кино и новости"),
              domains("rutube.ru kinopoisk.ru ivi.ru okko.tv tass.ru kommersant.ru lenta.ru ria.ru rbc.ru 1tv.ru "
                      "smotrim.ru premier.one kion.ru wink.ru kp.ru gazeta.ru rambler.ru iz.ru aif.ru rg.ru "
                      "vedomosti.ru mk.ru pnp.ru pikabu.ru ixbt.com ruwiki.ru"),
              { } },
            { "tv",
              Client::tr("Телеканалы и спорт"),
              domains("ntv.ru russian.rt.com otr-online.ru tvc.ru tv3.ru mir24.tv tnt-online.ru ctc.ru spas.tv 5-tv.ru "
                      "ren.tv friday.ru domashniy.ru muz-tv.ru tvzvezda.ru vmeste-rf.tv matchtv.ru 360.ru dumatv.ru "
                      "soloviev.live sport24.ru vgtrk.ru vesti.ru khl.ru"),
              { } },
            { "regions",
              Client::tr("Государство и регионы"),
              domains("kremlin.ru government.ru duma.gov.ru council.gov.ru minfin.gov.ru digital.gov.ru rkn.gov.ru "
                      "mchs.gov.ru мвд.рф объясняем.рф честныйзнак.рф mosreg.ru gu.spb.ru tatarstan.ru permkrai.ru "
                      "egov66.ru myschool.edu.ru gorod.gov.spb.ru petersburgedu.ru dnevnik.ru"),
              { } },
            { "community",
              Client::tr("Здоровье и общество"),
              domains("medsi.ru mamadeti.ru emias.info minzdrav.gov.ru roskachestvo.gov.ru rsv.ru dobro.ru "
                      "lizaalert.org onf.ru znanierussia.ru myrosmol.ru tvoyhod.online zdrav.spb.ru k-vrachu.ru"),
              { } },
            { "business",
              Client::tr("Для работы"),
              domains("1c.ru kontur.ru kontur-extern.ru diadoc.ru tensor.ru sbis.ru saby.ru evotor.ru trueconf.ru "
                      "hrlink.ru rosseti.ru rosatom.ru rostec.ru rosneft.ru"),
              { } },
            { "desktop",
              Client::tr("Программы Windows"),
              { },
              { "vk.exe",
                "vk messenger.exe",
                "vkteams.exe",
                "vk teams.exe",
                "max.exe",
                "yandexdisk.exe",
                "yandex music.exe",
                "yandexmusic.exe",
                "яндекс музыка.exe",
                "cloudmailru.exe",
                "2gis.exe",
                "yandexdisk2.exe",
                "yandex.disk.exe",
                "yandextelemost.exe",
                "yandex.telemost.exe",
                "яндекс телемост.exe",
                "yandexmessenger.exe",
                "yandex.messenger.exe",
                "vk calls.exe",
                "vk messenger desktop.exe",
                "trueconf.exe",
                "trueconf_client.exe" } },
            { "office",
              Client::tr("Деловые программы Windows"),
              { },
              { "sbis3plugin.exe", "sbisplugin.exe", "saby.exe", "контур.толк.exe", "kontur.talk.exe", "1cv8.exe",
                "1cv8c.exe", "1cestart.exe" } }
        };
        return groups;
    }
}

void Client::loadRules()
{
    sites = preferences.value("sites").toStringList();
    presetRows.clear();
    activeSites.clear();
    programs.clear();
    const bool split = preferences.value("split", true).toBool();
    if (split)
        activeSites = sites;
    for (const auto &group : catalog()) {
        const bool enabled = preferences.value("groups/" + group.key, true).toBool();
        presetRows.append(QVariantMap { { "key", group.key },
                                        { "title", group.title },
                                        { "items", group.sites + group.programs },
                                        { "enabled", enabled } });
        if (enabled && split) {
            activeSites.append(group.sites);
            programs.append(group.programs);
        }
    }
    activeSites.removeDuplicates();
}

void Client::saveRule(const QString &key, const QVariant &value)
{
    preferences.setValue(key, value);
    preferences.sync();
    optionError = preferences.status() == QSettings::NoError ? QString() : tr("Не удалось сохранить исключения.");
    loadRules();
    emit changed();
}

void Client::setGroup(const QString &key, bool enabled)
{
    if (state != "idle")
        return;
    for (const auto &group : catalog()) {
        if (group.key == key) {
            saveRule("groups/" + key, enabled);
            return;
        }
    }
}

bool Client::addSite(QString input)
{
    if (state != "idle")
        return false;
    input = input.trimmed();
    if (input.startsWith("*."))
        input.remove(0, 2);
    const QUrl url(input.contains("://") ? input : "https://" + input, QUrl::StrictMode);
    QString name = QString::fromLatin1(QUrl::toAce(url.host())).toLower();
    if (name.endsWith('.'))
        name.chop(1);
    static const QRegularExpression allowed(
            R"(^([a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?\.)+[a-z](?:[a-z0-9-]{0,61}[a-z0-9])$)");
    if (!url.isValid() || (url.scheme() != "https" && url.scheme() != "http") || !url.userInfo().isEmpty()
        || !allowed.match(name).hasMatch() || name.size() > 253 || !QHostAddress(name).isNull())
        optionError = tr("Введите домен сайта, например example.org.");
    else if (sites.size() >= 256)
        optionError = tr("Можно добавить до 256 сайтов.");
    else if (sites.contains(name))
        optionError = tr("Этот сайт уже в вашем списке.");
    else {
        auto updated = sites;
        updated.append(name);
        saveRule("sites", updated);
        return optionError.isEmpty();
    }
    emit changed();
    return false;
}

void Client::removeSite(int index)
{
    if (state != "idle" || index < 0 || index >= sites.size())
        return;
    auto updated = sites;
    updated.removeAt(index);
    saveRule("sites", updated);
}

QJsonObject Client::connectionProfile() const
{
    auto profile = data[mode == 0 ? "direct" : "relay"].toObject();
    if (mode == 1) {
        profile["workers"] = workers;
        profile["transport"] = transport;
    }
    profile["reconnect"] = preferences.value("reconnect", true).toBool();
    profile["expires"] = data["expires"].toInteger();
    if (preferences.value("split", true).toBool()) {
        profile["exclude"] = QJsonArray::fromStringList(apps);
        profile["domains"] = QJsonArray::fromStringList(activeSites);
        profile["programs"] = QJsonArray::fromStringList(programs);
    }
    return profile;
}
