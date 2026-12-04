#include "TrackerList.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QSaveFile>

const QStringList TrackerList::Sources = {
    QStringLiteral("https://raw.githubusercontent.com/ngosang/trackerslist/master/trackers_best.txt"),
    QStringLiteral("https://cdn.jsdelivr.net/gh/ngosang/trackerslist@master/trackers_best.txt"),
    QStringLiteral("https://ngosang.github.io/trackerslist/trackers_best.txt"),
};

TrackerList::TrackerList(QString cacheFile, QStringList builtIn, Fetch fetch, QStringList sources, qint64 maxAgeMs,
                         std::function<qint64()> now)
    : m_cacheFile(std::move(cacheFile))
    , m_builtIn(std::move(builtIn))
    , m_fetch(std::move(fetch))
    , m_sources(std::move(sources))
    , m_maxAgeMs(maxAgeMs)
    , m_now(std::move(now))
{
}

qint64 TrackerList::now() const { return m_now ? m_now() : QDateTime::currentMSecsSinceEpoch(); }

QStringList TrackerList::current()
{
    if (!m_cached) m_cached = read();
    return m_cached ? *m_cached : m_builtIn;
}

QCoro::Task<void> TrackerList::refresh()
{
    const QFileInfo saved(m_cacheFile);
    if (saved.isFile() && now() - saved.lastModified().toMSecsSinceEpoch() < m_maxAgeMs && read()) co_return;
    for (const QString &source : std::as_const(m_sources)) {
        QStringList list;
        try {
            list = parse(QString::fromUtf8(co_await m_fetch(QUrl(source))));
        } catch (...) {
            continue;
        }
        if (list.isEmpty()) continue;
        QDir().mkpath(QFileInfo(m_cacheFile).absolutePath());
        QSaveFile file(m_cacheFile);
        if (file.open(QIODevice::WriteOnly)) {
            file.write(list.join(QLatin1Char('\n')).toUtf8());
            file.commit();
        }
        m_cached = list;
        co_return;
    }
}

std::optional<QStringList> TrackerList::read() const
{
    QFile file(m_cacheFile);
    if (!file.open(QIODevice::ReadOnly)) return std::nullopt;
    const QStringList list = parse(QString::fromUtf8(file.readAll()));
    if (list.isEmpty()) return std::nullopt;
    return list;
}

QStringList TrackerList::parse(const QString &text)
{
    QStringList out;
    for (const QString &raw : text.split(QLatin1Char('\n'))) {
        const QString line = raw.trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')) || line.size() > 200) continue;
        const QUrl url(line, QUrl::StrictMode);
        const QString scheme = url.scheme().toLower();
        if (!url.isValid() || url.host().isEmpty()) continue;
        if (scheme != QLatin1String("udp") && scheme != QLatin1String("http") && scheme != QLatin1String("https")) continue;
        if (out.contains(line)) continue;
        out.append(line);
        if (out.size() == Max) break;
    }
    return out;
}
