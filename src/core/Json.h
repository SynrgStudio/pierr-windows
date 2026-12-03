#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QList>
#include <QMap>
#include <QMetaType>
#include <QVariant>

#include <functional>
#include <optional>

/**
 * JSON for Q_GADGET structs, through their properties (`Q_PROPERTY(T name MEMBER name)`), the way
 * the Kotlin app's kotlinx.serialization reads and writes the same files:
 * - unknown keys are ignored, missing or null ones keep the member's default;
 * - every property is written, except nulls (a null QString, an invalid QVariant);
 * - enums are written by name ("Movie").
 * Lists and maps of gadgets need `Json::registerGadget<T>()` once (core/Registry.cpp does it).
 */
namespace Json {

struct Converter
{
    std::function<QJsonValue(const QVariant &)> to;
    std::function<QVariant(const QJsonValue &)> from;
    std::function<QVariant(const QVariant &)> toQml;
};
void addConverter(QMetaType type, Converter converter);

QJsonValue toJson(const QVariant &value);
QVariant fromJson(const QJsonValue &json, QMetaType type);

QJsonObject gadgetToJson(const void *gadget, const QMetaObject *meta);
void gadgetFromJson(void *gadget, const QMetaObject *meta, const QJsonObject &json);
QVariantMap gadgetToQml(const void *gadget, const QMetaObject *meta);

/** For QML: gadgets become JS objects, lists arrays, enums their names. */
QVariant toQml(const QVariant &value);

template<class T> QJsonObject toObject(const T &value) { return gadgetToJson(&value, &T::staticMetaObject); }
template<class T> T fromObject(const QJsonObject &json)
{
    T value{};
    gadgetFromJson(&value, &T::staticMetaObject, json);
    return value;
}
template<class T> QVariantMap toMap(const T &value) { return gadgetToQml(&value, &T::staticMetaObject); }

template<class T> QJsonArray toArray(const QList<T> &list)
{
    QJsonArray out;
    for (const T &item : list) out.append(toObject(item));
    return out;
}
template<class T> QList<T> fromArray(const QJsonValue &json)
{
    QList<T> out;
    for (const QJsonValue &item : json.toArray())
        if (item.isObject()) out.append(fromObject<T>(item.toObject()));
    return out;
}
template<class T> QVariantList toList(const QList<T> &list)
{
    QVariantList out;
    out.reserve(list.size());
    for (const T &item : list) out.append(toMap(item));
    return out;
}

/** Lets lists (`QList<T>`) and string-keyed maps (`QMap<QString, T>`) of a gadget be (de)serialized. */
template<class T> void registerGadget()
{
    addConverter(QMetaType::fromType<QList<T>>(), {
        [](const QVariant &v) -> QJsonValue { return toArray(v.value<QList<T>>()); },
        [](const QJsonValue &j) -> QVariant { return QVariant::fromValue(fromArray<T>(j)); },
        [](const QVariant &v) -> QVariant { return toList(v.value<QList<T>>()); },
    });
    addConverter(QMetaType::fromType<QMap<QString, T>>(), {
        [](const QVariant &v) -> QJsonValue {
            QJsonObject out;
            const auto map = v.value<QMap<QString, T>>();
            for (auto it = map.begin(); it != map.end(); ++it) out.insert(it.key(), toObject(it.value()));
            return out;
        },
        [](const QJsonValue &j) -> QVariant {
            QMap<QString, T> out;
            const QJsonObject o = j.toObject();
            for (auto it = o.begin(); it != o.end(); ++it)
                if (it.value().isObject()) out.insert(it.key(), fromObject<T>(it.value().toObject()));
            return QVariant::fromValue(out);
        },
        [](const QVariant &v) -> QVariant {
            QVariantMap out;
            const auto map = v.value<QMap<QString, T>>();
            for (auto it = map.begin(); it != map.end(); ++it) out.insert(it.key(), toMap(it.value()));
            return out;
        },
    });
}

/**
 * Optional nested gadgets are QVariant properties (READ/WRITE through these): what JSON gives them
 * is a map, which becomes the gadget here.
 */
template<class T> std::optional<T> optional(const QVariant &v)
{
    if (!v.isValid() || v.isNull()) return std::nullopt;
    if (v.metaType() == QMetaType::fromType<T>()) return v.value<T>();
    if (v.canConvert<QVariantMap>()) return fromObject<T>(QJsonObject::fromVariantMap(v.toMap()));
    return std::nullopt;
}
template<class T> QVariant variant(const std::optional<T> &v) { return v ? QVariant::fromValue(*v) : QVariant(); }

/** Small readers for hand-parsed responses (APIs whose JSON isn't one of our structs). */
inline QString str(const QJsonValue &v, const QString &fallback = {})
{
    if (v.isString()) return v.toString();
    if (v.isDouble()) return QString::number(v.toDouble(), 'g', 15);
    return fallback;
}
inline int integer(const QJsonValue &v, int fallback = 0)
{
    if (v.isDouble()) return v.toInt(fallback);
    if (v.isString()) {
        bool ok = false;
        const int n = v.toString().toInt(&ok);
        return ok ? n : fallback;
    }
    return fallback;
}
inline double number(const QJsonValue &v, double fallback = 0)
{
    if (v.isDouble()) return v.toDouble();
    if (v.isString()) {
        bool ok = false;
        const double n = v.toString().toDouble(&ok);
        return ok ? n : fallback;
    }
    return fallback;
}
QStringList strings(const QJsonValue &v);

}
