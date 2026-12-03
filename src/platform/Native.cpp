#include "Native.h"

#include <QWindow>

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>
#include <dwmapi.h>
#include <shobjidl.h>
#include <psapi.h>

#include <thread>
#include <vector>

namespace {
constexpr COLORREF kBackground = RGB(0x07, 0x08, 0x0B);
constexpr COLORREF kText = RGB(0xF4, 0xF6, 0xFA);
constexpr DWORD kUseImmersiveDarkMode = 20;
constexpr DWORD kCaptionColor = 35;
constexpr DWORD kTextColor = 36;

PROCESS_MEMORY_COUNTERS_EX memory()
{
    PROCESS_MEMORY_COUNTERS_EX counters{};
    counters.cb = sizeof(counters);
    GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS *>(&counters), sizeof(counters));
    return counters;
}

/** Asks Direct3D 9 about the GPU, and keeps the answer's object for the app's lifetime. */
void openDirect3D9()
{
    HMODULE d3d9 = LoadLibraryW(L"d3d9.dll");
    if (!d3d9) return;
    using Create = HRESULT(WINAPI *)(UINT, IUnknown **);
    auto create = reinterpret_cast<Create>(GetProcAddress(d3d9, "Direct3DCreate9Ex"));
    IUnknown *d3d = nullptr;
    if (!create || FAILED(create(32 /* D3D_SDK_VERSION */, &d3d)) || !d3d) return;
    // D3DADAPTER_IDENTIFIER9, and IDirect3D9::GetAdapterIdentifier (its 6th method).
    struct Identifier { char driver[512], description[512], deviceName[32]; LARGE_INTEGER version; DWORD vendor, device, subSys, revision; GUID guid; DWORD whql; } id;
    using GetIdentifier = HRESULT(STDMETHODCALLTYPE *)(IUnknown *, UINT, DWORD, Identifier *);
    reinterpret_cast<GetIdentifier>((*reinterpret_cast<void ***>(d3d))[5])(d3d, 0, 0, &id);
    // Never released: that would unload the driver, and the next query would verify it again.
}

/** A throwaway window and OpenGL context: what takes long is loading the driver, which stays. */
void openOpenGl()
{
    WNDCLASSW wc{};
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"PierrGlPreload";
    RegisterClassW(&wc);
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"", WS_OVERLAPPEDWINDOW, 0, 0, 1, 1, nullptr, nullptr, wc.hInstance, nullptr);
    if (!hwnd) return;
    HDC dc = GetDC(hwnd);
    PIXELFORMATDESCRIPTOR pfd{};
    pfd.nSize = sizeof(pfd);
    pfd.nVersion = 1;
    pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pfd.iPixelType = PFD_TYPE_RGBA;
    pfd.cColorBits = 32;
    pfd.cDepthBits = 24;
    pfd.cStencilBits = 8;
    if (int format = ChoosePixelFormat(dc, &pfd); format && SetPixelFormat(dc, format, &pfd)) {
        if (HGLRC rc = wglCreateContext(dc)) {
            wglMakeCurrent(dc, rc);
            wglMakeCurrent(nullptr, nullptr);
            wglDeleteContext(rc);
        }
    }
    ReleaseDC(hwnd, dc);
    DestroyWindow(hwnd);
    UnregisterClassW(wc.lpszClassName, wc.hInstance);
}
}

void Native::styleWindow(QWindow *window)
{
    auto hwnd = reinterpret_cast<HWND>(window->winId());
    BOOL dark = TRUE;
    DwmSetWindowAttribute(hwnd, kUseImmersiveDarkMode, &dark, sizeof(dark));
    COLORREF caption = kBackground, text = kText;
    DwmSetWindowAttribute(hwnd, kCaptionColor, &caption, sizeof(caption));
    DwmSetWindowAttribute(hwnd, kTextColor, &text, sizeof(text));
    // What Windows paints in the parts of a resized window that have no frame yet.
    SetClassLongPtrW(hwnd, GCLP_HBRBACKGROUND, reinterpret_cast<LONG_PTR>(CreateSolidBrush(kBackground)));
}

void Native::warmUpGpu()
{
    std::thread(openDirect3D9).detach();
    std::thread(openOpenGl).detach();
}

double Native::msSinceProcessStart()
{
    FILETIME created, exited, kernel, user, now;
    GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user);
    GetSystemTimePreciseAsFileTime(&now);
    auto ticks = [](const FILETIME &t) { return (ULONGLONG(t.dwHighDateTime) << 32) | t.dwLowDateTime; };
    return double(ticks(now) - ticks(created)) / 10'000.0;
}

double Native::processCpuMs()
{
    FILETIME created, exited, kernel, user;
    GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user);
    auto ticks = [](const FILETIME &t) { return (ULONGLONG(t.dwHighDateTime) << 32) | t.dwLowDateTime; };
    return double(ticks(kernel) + ticks(user)) / 10'000.0;
}

double Native::privateMb() { return memory().PrivateUsage / 1048576.0; }
double Native::workingSetMb() { return memory().WorkingSetSize / 1048576.0; }

QString Native::choosePath(PathDialog kind, quintptr owner, const QString &fileName, const QStringList &filter)
{
    const bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE));
    QString chosen;
    IFileDialog *dialog = nullptr;
    const HRESULT made = kind == PathDialog::SaveFile
        ? CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(reinterpret_cast<IFileSaveDialog **>(&dialog)))
        : CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(reinterpret_cast<IFileOpenDialog **>(&dialog)));
    if (SUCCEEDED(made)) {
        DWORD options = 0;
        dialog->GetOptions(&options);
        options |= FOS_FORCEFILESYSTEM;
        if (kind == PathDialog::Folder) options |= FOS_PICKFOLDERS;
        dialog->SetOptions(options);
        if (filter.size() == 2) {
            const std::wstring name = filter[0].toStdWString(), pattern = filter[1].toStdWString();
            const COMDLG_FILTERSPEC spec{name.c_str(), pattern.c_str()};
            dialog->SetFileTypes(1, &spec);
            dialog->SetDefaultExtension(pattern.substr(pattern.find_last_of(L'.') + 1).c_str());
        }
        if (!fileName.isEmpty()) dialog->SetFileName(reinterpret_cast<LPCWSTR>(fileName.utf16()));
        IShellItem *item = nullptr;
        if (SUCCEEDED(dialog->Show(reinterpret_cast<HWND>(owner))) && SUCCEEDED(dialog->GetResult(&item))) {
            PWSTR path = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
                chosen = QString::fromWCharArray(path);
                CoTaskMemFree(path);
            }
            item->Release();
        }
        dialog->Release();
    }
    if (com) CoUninitialize();
    return chosen;
}

qint64 Native::processListeningOn(quint16 port)
{
    ULONG size = 0;
    GetExtendedTcpTable(nullptr, &size, FALSE, AF_INET, TCP_TABLE_OWNER_PID_LISTENER, 0);
    std::vector<char> buffer(size);
    auto *table = reinterpret_cast<MIB_TCPTABLE_OWNER_PID *>(buffer.data());
    if (GetExtendedTcpTable(table, &size, FALSE, AF_INET, TCP_TABLE_OWNER_PID_LISTENER, 0) != NO_ERROR) return 0;
    for (DWORD i = 0; i < table->dwNumEntries; ++i)
        if (ntohs(u_short(table->table[i].dwLocalPort)) == port) return table->table[i].dwOwningPid;
    return 0;
}

void Native::setAppId() { SetCurrentProcessExplicitAppUserModelID(AppId); }

void Native::setRunAtSignIn(const QString &name, const QString &command, bool on)
{
    HKEY key;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, LR"(Software\Microsoft\Windows\CurrentVersion\Run)", 0, KEY_SET_VALUE, &key) != ERROR_SUCCESS) return;
    const std::wstring value = name.toStdWString();
    if (on) {
        const std::wstring data = command.toStdWString();
        RegSetValueExW(key, value.c_str(), 0, REG_SZ, reinterpret_cast<const BYTE *>(data.c_str()), DWORD((data.size() + 1) * sizeof(wchar_t)));
    } else {
        RegDeleteValueW(key, value.c_str());
    }
    RegCloseKey(key);
}
