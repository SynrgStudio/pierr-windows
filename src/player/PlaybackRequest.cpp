#include "PlaybackRequest.h"

#include "Registry.h"
#include "Strings.h"

#include <QHash>
#include <QLocale>

PIERR_REGISTER(Json::registerGadget<PlaybackRequest>());

QString PlaybackRequest::stremioId() const
{
    if (imdbId.isEmpty()) return {};
    if (season.isValid() && episode.isValid()) return QStringLiteral("%1:%2:%3").arg(imdbId).arg(season.toInt()).arg(episode.toInt());
    return imdbId;
}

QString PlaybackRequest::displaySubtitle() const
{
    if (!season.isValid() || !episode.isValid()) return {};
    if (!episodeTitle.isEmpty()) return Strings::get("player_episode_label_titled", {season, episode, episodeTitle});
    return Strings::get("player_episode_label", {season, episode});
}

PlaybackRequest PlaybackRequest::resume(const ProgressEntry &entry, const SavedStream &stream)
{
    PlaybackRequest r;
    r.type = entry.type;
    r.tmdbId = entry.tmdbId;
    r.imdbId = entry.imdbId;
    r.season = entry.season;
    r.episode = entry.episode;
    r.title = entry.title;
    r.episodeTitle = entry.episodeTitle;
    r.poster = entry.poster;
    r.backdrop = entry.backdrop;
    r.still = entry.still;
    r.stream = stream;
    r.startPositionMs = !entry.finished() && entry.positionMs > 30'000 ? entry.positionMs : 0;
    return r;
}

QString Languages::toIso2(const QString &lang)
{
    static const QHash<QString, QString> map = {
        {"spa", "es"}, {"esp", "es"}, {"spl", "es"}, {"spn", "es"}, {"eng", "en"}, {"por", "pt"}, {"pob", "pt"}, {"pt-br", "pt"},
        {"fre", "fr"}, {"fra", "fr"}, {"ger", "de"}, {"deu", "de"}, {"ita", "it"}, {"jpn", "ja"}, {"kor", "ko"},
        {"chi", "zh"}, {"zho", "zh"}, {"rus", "ru"}, {"ara", "ar"}, {"tur", "tr"}, {"pol", "pl"}, {"dut", "nl"},
        {"nld", "nl"}, {"swe", "sv"}, {"nor", "no"}, {"dan", "da"}, {"fin", "fi"}, {"gre", "el"}, {"ell", "el"},
        {"heb", "he"}, {"hin", "hi"}, {"hun", "hu"}, {"cze", "cs"}, {"ces", "cs"}, {"rum", "ro"}, {"ron", "ro"},
        {"ukr", "uk"}, {"vie", "vi"}, {"tha", "th"}, {"ind", "id"}, {"may", "ms"}, {"msa", "ms"}, {"cat", "ca"},
    };
    const QString l = lang.trimmed().toLower();
    if (l.isEmpty()) return {};
    return map.value(l, l.left(2));
}

bool Languages::matches(const QString &lang, const QString &iso2) { return !iso2.isEmpty() && toIso2(lang) == iso2; }

QString Languages::label(const QString &lang)
{
    const QString code = toIso2(lang);
    if (code.isEmpty()) return Strings::get("subs_language_unknown");
    const QLocale target(code);
    const QLocale ui(Strings::instance().language());
    // The language's name in the interface language.
    QString name = target.language() == QLocale::C ? QString() : QLocale::languageToString(target.language());
    if (ui.language() != QLocale::English && target.language() != QLocale::C) {
        // Qt names languages in English; their own name is the closest it gets in other languages,
        // except for the interface's own language and the common ones it knows.
        static const QHash<QString, QHash<QString, QString>> names = {
            {"es", {{"en", "Inglés"}, {"es", "Español"}, {"pt", "Portugués"}, {"fr", "Francés"}, {"de", "Alemán"}, {"it", "Italiano"}, {"ja", "Japonés"}, {"ko", "Coreano"}, {"zh", "Chino"}, {"ru", "Ruso"}, {"ar", "Árabe"}}},
            {"pt", {{"en", "Inglês"}, {"es", "Espanhol"}, {"pt", "Português"}, {"fr", "Francês"}, {"de", "Alemão"}, {"it", "Italiano"}, {"ja", "Japonês"}, {"ko", "Coreano"}, {"zh", "Chinês"}, {"ru", "Russo"}, {"ar", "Árabe"}}},
        };
        const QString translated = names.value(Strings::instance().language()).value(code);
        name = !translated.isEmpty() ? translated : target.nativeLanguageName();
    }
    if (name.isEmpty()) name = lang.isEmpty() ? code : lang;
    name[0] = name[0].toUpper();
    const QString l = lang.toLower();
    return l == QLatin1String("pob") || l == QLatin1String("pt-br") ? Strings::get("subs_language_brazil", {name}) : name;
}
