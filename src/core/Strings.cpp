#include "Strings.h"

#include <QDir>
#include <QFile>
#include <QJSEngine>
#include <QLocale>
#include <QRegularExpression>
#include <QXmlStreamReader>

namespace {
const QString kRoot = QStringLiteral(":/qt/qml/Pierr/strings/");

/** Android's text escapes that the sync script leaves: \n, \t, \u…, and quotes around the text. */
QString unescape(QString text)
{
    text = text.trimmed();
    if (text.size() >= 2 && text.startsWith('"') && text.endsWith('"')) text = text.mid(1, text.size() - 2);
    QString out;
    out.reserve(text.size());
    for (int i = 0; i < text.size(); ++i) {
        const QChar c = text[i];
        if (c != '\\' || i + 1 >= text.size()) {
            out += c;
            continue;
        }
        const QChar n = text[++i];
        if (n == 'n') out += '\n';
        else if (n == 't') out += '\t';
        else if (n == 'u' && i + 4 < text.size()) {
            out += QChar(text.mid(i + 1, 4).toUShort(nullptr, 16));
            i += 4;
        } else out += n;
    }
    return out;
}
}

Strings &Strings::instance()
{
    static Strings *strings = new Strings();
    return *strings;
}

Strings *Strings::create(QQmlEngine *, QJSEngine *)
{
    QJSEngine::setObjectOwnership(&instance(), QJSEngine::CppOwnership);
    return &instance();
}

Strings::Strings(QObject *parent) : QObject(parent) { setLanguage({}); }

void Strings::setLanguage(const QString &language)
{
    QString lang = language;
    if (lang.isEmpty()) lang = QLocale::system().name().section('_', 0, 0);
    if (lang != QLatin1String("es") && lang != QLatin1String("pt")) lang = QStringLiteral("en");
    if (lang == m_language && !m_text.isEmpty()) return;
    m_language = lang;
    m_text.clear();
    m_plurals.clear();
    // English first: anything a translation lacks falls back to it.
    load(QStringLiteral("values"));
    if (lang != QLatin1String("en")) load("values-" + lang);
    Q_EMIT languageChanged();
}

void Strings::load(const QString &folder)
{
    const QDir dir(kRoot + folder);
    for (const QString &name : dir.entryList({QStringLiteral("*.xml")}, QDir::Files)) {
        QFile file(dir.filePath(name));
        if (!file.open(QIODevice::ReadOnly)) continue;
        QXmlStreamReader xml(&file);
        QString plural;
        while (!xml.atEnd()) {
            if (!xml.readNextStartElement()) continue;
            const auto tag = xml.name();
            if (tag == QLatin1String("string")) {
                const QString key = xml.attributes().value(QLatin1String("name")).toString();
                m_text.insert(key, unescape(xml.readElementText(QXmlStreamReader::IncludeChildElements)));
            } else if (tag == QLatin1String("plurals")) {
                plural = xml.attributes().value(QLatin1String("name")).toString();
            } else if (tag == QLatin1String("item") && !plural.isEmpty()) {
                const QString quantity = xml.attributes().value(QLatin1String("quantity")).toString();
                m_plurals[plural].insert(quantity, unescape(xml.readElementText(QXmlStreamReader::IncludeChildElements)));
            }
        }
    }
}

QString Strings::format(const QString &pattern, const QVariantList &args)
{
    static const QRegularExpression placeholder(QStringLiteral(R"(%(?:(\d+)\$)?(\.\d+)?([sdf%]))"));
    QString out;
    int last = 0;
    int next = 0;
    auto it = placeholder.globalMatch(pattern);
    while (it.hasNext()) {
        const auto m = it.next();
        out += pattern.mid(last, m.capturedStart() - last);
        last = m.capturedEnd();
        const QChar kind = m.captured(3).at(0);
        if (kind == '%') {
            out += '%';
            continue;
        }
        const int index = m.captured(1).isEmpty() ? next++ : m.captured(1).toInt() - 1;
        const QVariant arg = args.value(index);
        if (kind == 'd') out += QString::number(arg.toLongLong());
        else if (kind == 'f') {
            const int decimals = m.captured(2).isEmpty() ? 6 : m.captured(2).mid(1).toInt();
            out += QLocale().toString(arg.toDouble(), 'f', decimals);
        } else out += arg.toString();
    }
    out += pattern.mid(last);
    return out;
}

QString Strings::t(const QString &key, const QVariantList &args) const
{
    const auto it = m_text.constFind(key);
    if (it == m_text.constEnd()) return key;
    return args.isEmpty() ? *it : format(*it, args);
}

QString Strings::p(const QString &key, int count, const QVariantList &args) const
{
    const auto forms = m_plurals.constFind(key);
    if (forms == m_plurals.constEnd()) return t(key, args);
    // English, Spanish and Portuguese: "one" for 1, "other" otherwise (Portuguese also says "one" for 0).
    const bool one = count == 1 || (count == 0 && m_language == QLatin1String("pt"));
    QString pattern = forms->value(one ? QStringLiteral("one") : QStringLiteral("other"));
    if (pattern.isEmpty()) pattern = forms->value(QStringLiteral("other"));
    return format(pattern, args.isEmpty() ? QVariantList{count} : args);
}
