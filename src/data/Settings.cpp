#include "Settings.h"

#include <QLocale>
#include <QMetaProperty>

QString AddonEntry::baseUrl() const
{
    QString url = transportUrl.section('?', 0, 0);
    if (url.endsWith(QLatin1String("/manifest.json"))) url.chop(int(qstrlen("/manifest.json")));
    while (url.endsWith('/')) url.chop(1);
    return url;
}

bool AddonEntry::supports(const QString &resource, const QString &type, const QString &itemId) const
{
    for (const AddonResource &res : resources) {
        if (res.name != resource) continue;
        const QStringList resTypes = res.types.isValid() ? res.types.toStringList() : types;
        if (!resTypes.contains(type)) return false;
        const QStringList prefixes = (res.idPrefixes.isValid() ? res.idPrefixes : idPrefixes).toStringList();
        if (prefixes.isEmpty()) return true;
        for (const QString &prefix : prefixes)
            if (itemId.startsWith(prefix)) return true;
        return false;
    }
    return false;
}

/**
 * Spanish systems get Latin American Spanish metadata (Spain's own in Spain), Portuguese ones
 * Brazilian Portuguese (Portugal's own in Portugal); everyone else, English.
 */
QString Settings::defaultMetadataLanguage()
{
    const QLocale locale = QLocale::system();
    switch (locale.language()) {
    case QLocale::Spanish: return locale.territory() == QLocale::Spain ? QStringLiteral("es-ES") : QStringLiteral("es-MX");
    case QLocale::Portuguese: return locale.territory() == QLocale::Portugal ? QStringLiteral("pt-PT") : QStringLiteral("pt-BR");
    default: return QStringLiteral("en-US");
    }
}

QString Settings::defaultRegion()
{
    const QString country = QLocale::system().name().section('_', 1, 1);
    return country.isEmpty() ? QStringLiteral("US") : country;
}

QString Settings::defaultSubtitleLanguage()
{
    const QString lang = QLocale::system().name().section('_', 0, 0);
    return lang == QLatin1String("es") || lang == QLatin1String("pt") ? lang : QStringLiteral("");
}

SettingsRepository::SettingsRepository(QObject *parent) : QObject(parent), m_store(QStringLiteral("settings.json"))
{
    connect(&m_store, &StoreBase::changed, this, &SettingsRepository::changed);
}

QVariantMap SettingsRepository::values() const { return Json::toMap(m_store.value()); }

void SettingsRepository::set(const QString &name, const QVariant &value)
{
    const QMetaObject &meta = Settings::staticMetaObject;
    const int index = meta.indexOfProperty(name.toLatin1().constData());
    if (index < 0) return;
    const QMetaProperty p = meta.property(index);
    QVariant v = value;
    if (!v.convert(p.metaType())) return;
    update([&](Settings &s) { p.writeOnGadget(&s, v); });
}
