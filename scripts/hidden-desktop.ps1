# Runs a program on a separate Windows desktop that is never shown, and waits for it: for app tests
# (--bench, --tour) that would otherwise open windows over yours and take the focus. Programs it
# starts (rqbit, later) stay on that desktop too. Returns the program's exit code.
#   .\scripts\hidden-desktop.ps1 -Program build\release\pierr.exe -Arguments '--bench'
param(
    [Parameter(Mandatory = $true)][string]$Program,
    [Parameter(ValueFromRemainingArguments = $true)][string[]]$Arguments,
    [int]$TimeoutSeconds = 300
)

if (-not ('HiddenDesktop' -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.ComponentModel;
using System.Runtime.InteropServices;

public static class HiddenDesktop {
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    struct StartupInfo {
        public int cb; public string lpReserved; public string lpDesktop; public string lpTitle;
        public int dwX, dwY, dwXSize, dwYSize, dwXCountChars, dwYCountChars, dwFillAttribute, dwFlags;
        public short wShowWindow, cbReserved2;
        public IntPtr lpReserved2, hStdInput, hStdOutput, hStdError;
    }

    [StructLayout(LayoutKind.Sequential)]
    struct ProcessInformation { public IntPtr hProcess, hThread; public int dwProcessId, dwThreadId; }

    [DllImport("user32.dll", SetLastError = true, CharSet = CharSet.Unicode)]
    static extern IntPtr CreateDesktop(string name, IntPtr device, IntPtr devMode, int flags, uint access, IntPtr attributes);
    [DllImport("user32.dll")] static extern bool CloseDesktop(IntPtr desktop);
    [DllImport("kernel32.dll", SetLastError = true, CharSet = CharSet.Unicode)]
    static extern bool CreateProcess(string app, string commandLine, IntPtr pa, IntPtr ta, bool inherit, uint flags,
        IntPtr env, string dir, ref StartupInfo si, out ProcessInformation pi);
    [DllImport("kernel32.dll")] static extern uint WaitForSingleObject(IntPtr handle, uint ms);
    [DllImport("kernel32.dll")] static extern bool GetExitCodeProcess(IntPtr process, out uint code);
    [DllImport("kernel32.dll")] static extern bool TerminateProcess(IntPtr process, uint code);
    [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr handle);

    public static int Run(string commandLine, string dir, uint timeoutMs) {
        const string name = "PierrTests";
        IntPtr desktop = CreateDesktop(name, IntPtr.Zero, IntPtr.Zero, 0, 0x10000000 /* GENERIC_ALL */, IntPtr.Zero);
        if (desktop == IntPtr.Zero) throw new Win32Exception();
        try {
            var si = new StartupInfo();
            si.cb = Marshal.SizeOf(si);
            si.lpDesktop = @"WinSta0\" + name;
            ProcessInformation pi;
            if (!CreateProcess(null, commandLine, IntPtr.Zero, IntPtr.Zero, false, 0, IntPtr.Zero, dir, ref si, out pi))
                throw new Win32Exception();
            try {
                if (WaitForSingleObject(pi.hProcess, timeoutMs) != 0) {
                    TerminateProcess(pi.hProcess, 1);
                    return -1;
                }
                uint code;
                GetExitCodeProcess(pi.hProcess, out code);
                return (int)code;
            } finally {
                CloseHandle(pi.hThread);
                CloseHandle(pi.hProcess);
            }
        } finally {
            CloseDesktop(desktop);
        }
    }
}
'@
}

$exe = (Resolve-Path $Program).Path
$line = (@($exe) + @($Arguments | Where-Object { $_ })) | ForEach-Object { if ($_ -match '\s') { '"' + $_ + '"' } else { $_ } }
$code = [HiddenDesktop]::Run(($line -join ' '), (Get-Location).Path, [uint32]($TimeoutSeconds * 1000))
if ($code -eq -1) { Write-Warning "Stopped after $TimeoutSeconds s" }
$code
