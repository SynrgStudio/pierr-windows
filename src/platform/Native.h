#pragma once

#include <QStringList>

class QWindow;

/** The few Windows calls Qt doesn't cover. */
namespace Native {
/** A dark title bar in the app's background color (Windows 11), and the same color behind the
 *  window while it resizes. */
void styleWindow(QWindow *window);
/**
 * Loads the GPU driver on other threads while the interface loads (call it first thing). Qt asks
 * Direct3D 9 about the GPU when it creates the window, and NVIDIA's loader then verifies its
 * driver's signature (~300 ms of hashing, every time it is loaded): one Direct3D 9 object kept
 * open keeps it loaded. The OpenGL driver (for the scene and mpv) takes another ~200 ms.
 */
void warmUpGpu();
/** Pierr's identity for Windows (AppUserModelID, the same as the installer's shortcuts): the
 *  media flyout and notifications show it as Pierr, with its icon. */
inline constexpr const wchar_t *AppId = L"SynrgStudio.Pierr";
void setAppId();
/** Starts [command] when the user signs in to Windows (the Run key), or stops doing so. */
void setRunAtSignIn(const QString &name, const QString &command, bool on);
/** Milliseconds since this process was created (so startup timings include loading the DLLs). */
double msSinceProcessStart();
/** CPU time used by this process so far (all threads), in ms. */
double processCpuMs();
/** Private bytes and working set, in MB. */
double privateMb();
double workingSetMb();

enum class PathDialog { Folder, OpenFile, SaveFile };
/**
 * Windows' own folder / open / save dialog over [owner] (a window id). It blocks until closed, so
 * it runs on a thread of its own (as Qt's dialogs do). Returns the chosen path, or "" if cancelled.
 * [filter] is a name and pattern such as {"JSON", "*.json"}; [fileName] the suggested name.
 */
QString choosePath(PathDialog kind, quintptr owner, const QString &fileName = {}, const QStringList &filter = {});
/** The process listening on 127.0.0.1:[port] (TCP), or 0. */
qint64 processListeningOn(quint16 port);
}
