pragma Singleton
import QtQuick

// What any screen can ask the app to do (the Kotlin AppActions): open titles and screens, go back,
// play, show a note. The shell (Shell.qml) and the window (Main.qml) do the work.
QtObject {
    property var shell: null
    property var window: null
    /** The Home screen, for --bench. */
    property var home: null

    /** Opens a title's page. [item] is a MediaItem map ({id, type, title, posterPath, …}). */
    function open(item) {
        App.rememberPreview(item)
        push("Detail", { mediaType: item.type, tmdbId: item.id })
    }
    function openPerson(person, titleImdb) {
        push("Person", { name: person.name, personId: person.personId === undefined ? -1 : (person.personId || -1), photo: person.profilePath || "", titleImdb: titleImdb || "" })
    }
    function push(screen, props) { if (shell) shell.push(screen, props || {}) }
    function back() { return shell ? shell.back() : false }
    function select(tab) { if (shell) shell.select(tab) }
    /** Starts playback of a PlaybackRequest map. */
    function play(request) { if (window) window.play(request) }
    /** Carries on with a Continue entry: from its download, its last source, or its page. */
    function resume(entry) { if (window) window.resume(entry) }
    /** Opens the reader: {series, chapters, index} (ComicLibrary.readRequest). */
    function read(request) { if (window && request && request.chapters) window.read(request) }
    function prefetch(item) { if (item && item.id) App.prefetch(item) }
    function toast(text) { if (window) window.toast(text) }
}
