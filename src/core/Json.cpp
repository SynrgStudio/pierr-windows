#include "Json.h"

#include <QHash>
#include <QMetaEnum>
#include <QMetaProperty>
#include <QReadWriteLock>

namespace {
QHash<int, Json::Converter> &converters()
{
    static QHash<int, Json::Converter> map;
    return map;
}

/** The enum a metatype stands for, through the gadget or namespace that declares it (Q_ENUM). */
QMetaEnum enumOf(QMetaType type)
{
    const QMetaObject *meta = type.metaObject();
    if (!meta) return {};
    for (int i = 0; i < meta->enumeratorCount(); ++i)
        if (meta->enumerator(i).metaType() == type) return meta->enumerator(i);
    return {};
}

bool isNull(const QVariant &v)
{
    if (!v.isValid()) return true;
    if (v.metaType().id() == QMetaType::QString) return v.toString().isNull();
    if (v.metaType().id() == QMetaType::Nullptr) return true;
    return false;
}
}

void Json::addConverter(QMetaType type, Converter converter) { converters().insert(type.id(), std::move(converter)); }

QStringList Json::strings(const QJsonValue &v)
{
    QStringList out;
    for (const QJsonValue &item : v.toArray())
        if (item.isString()) out.append(item.toString());
    return out;
}

QJsonValue Json::toJson(const QVariant &value)
{
    if (isNull(value)) return QJsonValue::Null;
    const QMetaType type = value.metaType();
    switch (type.id()) {
    case QMetaType::Bool: return value.toBool();
    case QMetaType::Int:
    case QMetaType::Short:
    case QMetaType::UInt:
    case QMetaType::Long:
        return value.toInt();
    case QMetaType::LongLong:
    case QMetaType::ULongLong:
        return QJsonValue(value.toLongLong());
    case QMetaType::Double:
    case QMetaType::Float:
        return value.toDouble();
    case QMetaType::QString: return value.toString();
    case QMetaType::QStringList: return QJsonArray::fromStringList(value.toStringList());
    case QMetaType::QJsonValue: return value.toJsonValue();
    case QMetaType::QJsonObject: return value.toJsonObject();
    case QMetaType::QJsonArray: return value.toJsonArray();
    case QMetaType::QVariantList: {
        QJsonArray out;
        for (const QVariant &item : value.toList()) out.append(toJson(item));
        return out;
    }
    case QMetaType::QVariantMap: {
        QJsonObject out;
        const QVariantMap map = value.toMap();
        for (auto it = map.begin(); it != map.end(); ++it)
            if (!isNull(it.value())) out.insert(it.key(), toJson(it.value()));
        return out;
    }
    default: break;
    }
    if (type.flags() & QMetaType::IsEnumeration) {
        const QMetaEnum e = enumOf(type);
        const int raw = *static_cast<const int *>(value.constData());
        return e.isValid() ? QJsonValue(QString::fromLatin1(e.valueToKey(raw))) : QJsonValue(raw);
    }
    if (type.flags() & QMetaType::IsGadget) return gadgetToJson(value.constData(), type.metaObject());
    if (type == QMetaType::fromType<QList<int>>()) {
        QJsonArray out;
        for (int n : value.value<QList<int>>()) out.append(n);
        return out;
    }
    if (type == QMetaType::fromType<QList<qint64>>()) {
        QJsonArray out;
        for (qint64 n : value.value<QList<qint64>>()) out.append(QJsonValue(n));
        return out;
    }
    if (type == QMetaType::fromType<QList<double>>()) {
        QJsonArray out;
        for (double n : value.value<QList<double>>()) out.append(n);
        return out;
    }
    if (auto it = converters().constFind(type.id()); it != converters().constEnd()) return it->to(value);
    return QJsonValue::fromVariant(value);
}

QVariant Json::fromJson(const QJsonValue &json, QMetaType type)
{
    switch (type.id()) {
    case QMetaType::Bool: return json.isBool() ? json.toBool() : json.toString() == QLatin1String("true");
    case QMetaType::Int: return integer(json);
    case QMetaType::LongLong: return json.isDouble() ? json.toInteger() : json.toString().toLongLong();
    case QMetaType::Double: return number(json);
    case QMetaType::Float: return float(number(json));
    case QMetaType::QString: return str(json);
    case QMetaType::QStringList: return strings(json);
    case QMetaType::QVariant: return json.toVariant();
    case QMetaType::QJsonValue: return QVariant::fromValue(json);
    case QMetaType::QJsonObject: return json.toObject();
    case QMetaType::QJsonArray: return json.toArray();
    default: break;
    }
    if (type.flags() & QMetaType::IsEnumeration) {
        const QMetaEnum e = enumOf(type);
        bool ok = false;
        int raw = e.isValid() ? e.keyToValue(json.toString().toLatin1().constData(), &ok) : 0;
        if (!ok) raw = json.isDouble() ? json.toInt() : (e.isValid() ? e.value(0) : 0);
        return QVariant(type, &raw);
    }
    if (type.flags() & QMetaType::IsGadget) {
        QVariant out(type);
        gadgetFromJson(out.data(), type.metaObject(), json.toObject());
        return out;
    }
    if (type == QMetaType::fromType<QList<int>>()) {
        QList<int> out;
        for (const QJsonValue &v : json.toArray()) out.append(integer(v));
        return QVariant::fromValue(out);
    }
    if (type == QMetaType::fromType<QList<qint64>>()) {
        QList<qint64> out;
        for (const QJsonValue &v : json.toArray()) out.append(v.toInteger());
        return QVariant::fromValue(out);
    }
    if (type == QMetaType::fromType<QList<double>>()) {
        QList<double> out;
        for (const QJsonValue &v : json.toArray()) out.append(number(v));
        return QVariant::fromValue(out);
    }
    if (auto it = converters().constFind(type.id()); it != converters().constEnd()) return it->from(json);
    return json.toVariant();
}

QJsonObject Json::gadgetToJson(const void *gadget, const QMetaObject *meta)
{
    QJsonObject out;
    for (int i = 0; i < meta->propertyCount(); ++i) {
        const QMetaProperty p = meta->property(i);
        if (!p.isStored()) continue;
        const QVariant v = p.readOnGadget(gadget);
        if (isNull(v)) continue;
        out.insert(QString::fromLatin1(p.name()), toJson(v));
    }
    return out;
}

void Json::gadgetFromJson(void *gadget, const QMetaObject *meta, const QJsonObject &json)
{
    for (int i = 0; i < meta->propertyCount(); ++i) {
        const QMetaProperty p = meta->property(i);
        if (!p.isWritable()) continue;
        const auto it = json.constFind(QString::fromLatin1(p.name()));
        if (it == json.constEnd() || it->isNull() || it->isUndefined()) continue;
        p.writeOnGadget(gadget, fromJson(*it, p.metaType()));
    }
}

QVariantMap Json::gadgetToQml(const void *gadget, const QMetaObject *meta)
{
    QVariantMap out;
    for (int i = 0; i < meta->propertyCount(); ++i) {
        const QMetaProperty p = meta->property(i);
        out.insert(QString::fromLatin1(p.name()), toQml(p.readOnGadget(gadget)));
    }
    return out;
}

QVariant Json::toQml(const QVariant &value)
{
    if (!value.isValid()) return {};
    const QMetaType type = value.metaType();
    if (type.flags() & QMetaType::IsEnumeration) {
        const QMetaEnum e = enumOf(type);
        const int raw = *static_cast<const int *>(value.constData());
        return e.isValid() ? QVariant(QString::fromLatin1(e.valueToKey(raw))) : QVariant(raw);
    }
    if (type.flags() & QMetaType::IsGadget) return gadgetToQml(value.constData(), type.metaObject());
    if (auto it = converters().constFind(type.id()); it != converters().constEnd() && it->toQml) return it->toQml(value);
    if (type.id() == QMetaType::QVariantList) {
        QVariantList out;
        for (const QVariant &item : value.toList()) out.append(toQml(item));
        return out;
    }
    if (type == QMetaType::fromType<QList<int>>()) {
        QVariantList out;
        for (int n : value.value<QList<int>>()) out.append(n);
        return out;
    }
    return value;
}
