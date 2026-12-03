// --bench: opens the app, waits for Home's posters, scrolls it, and writes the timings and a
// screenshot (Bench.finish). Run it on the hidden desktop: scripts/hidden-desktop.ps1.
function start(win, homeScreen, player, Bench, scroll, timer) {
    const steps = []
    const wait = ms => steps.push({ wait: ms })
    const until = (check, name) => steps.push({ until: check, name: name })
    const run = fn => steps.push({ run: fn })
    const home = homeScreen

    until(() => home() && home().postersReady >= 6, "first_6_posters")
    run(() => Bench.markMemory("memory_home"))
    wait(1500)
    run(() => {
        Bench.startFrames()
        scroll.target = home()
        scroll.start()
    })
    wait(2700)
    run(() => Bench.stopFrames("scroll_home"))
    run(() => { home().contentY = 0 })
    wait(600)
    run(() => Bench.capture("home.png"))
    // A free video (Blender's Tears of Steel, CC BY 3.0), without sound.
    let clicked = 0
    run(() => {
        clicked = Bench.now()
        win.play({ type: "Movie", tmdbId: 133701, imdbId: "tt2285752", title: "Tears of Steel", startPositionMs: 0,
                   stream: { url: "https://download.blender.org/demo/movies/ToS/tears_of_steel_720p.mov", filename: "tears_of_steel_720p.mov" } })
    })
    until(() => player.item && player.item.video.started)
    run(() => Bench.mark("video_first_frame_after_click", Math.round(Bench.now() - clicked) + " ms"))
    wait(2000)
    run(() => Bench.capture("player.png"))
    run(() => Bench.markMemory("memory_playing"))
    // The seek bar's loaded mark, a few seconds in: the controls shown as if the mouse moved.
    wait(4000)
    run(() => { player.item.lastMove = Date.now(); Bench.mark("player_loaded", JSON.stringify(player.item.playback.loaded)) })
    wait(400)
    run(() => Bench.capture("player-loaded.png"))
    run(() => { player.item.panel = "tracks" })
    wait(2500)
    run(() => Bench.capture("player-tracks.png"))
    run(() => { player.item.panel = "cast" })
    wait(800)
    run(() => Bench.capture("player-cast.png"))
    run(() => { player.item.panel = ""; Bench.startFrames(); Bench.armResize("fullscreen_player"); win.toggleFullscreen() })
    wait(1500)
    run(() => { Bench.armResize("exit_fullscreen_player"); win.toggleFullscreen() })
    wait(1500)
    run(() => Bench.stopFrames("frames_while_playing"))
    // The mini player, and back.
    run(() => { win.toggleMini(); player.item.controller.togglePause() })
    wait(1500)
    run(() => { Bench.mark("mini_player", win.width + "x" + win.height + " at " + win.x + "," + win.y + " flags " + win.flags); Bench.capture("player-mini.png") })
    run(() => { win.toggleMini(); player.item.controller.togglePause() })
    wait(1200)
    run(() => Bench.mark("after_mini", win.width + "x" + win.height + " flags " + win.flags))
    run(() => player.item.close())
    wait(800)
    run(() => Bench.markMemory("memory_after_player"))
    run(() => Bench.finish())

    let index = 0
    let since = Bench.now()
    timer.triggered.connect(() => {
        const step = steps[index]
        if (!step) { timer.stop(); return }
        if (step.wait !== undefined) {
            if (Bench.now() - since < step.wait) return
        } else if (step.until) {
            if (!step.until()) {
                if (Bench.now() - since < 30000) return
                Bench.mark((step.name || "step_" + index) + "_timeout", true)
            } else if (step.name) {
                Bench.mark(step.name)
            }
        } else {
            step.run()
        }
        index++
        since = Bench.now()
    })
    timer.start()
}
