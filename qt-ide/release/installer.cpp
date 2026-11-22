// BlockFlow 1.0.0 - self contained setup bootstrap.
// Embeds BlockFlow.cab as a resource, extracts it with the Windows
// extrac32.exe, creates Start Menu / Desktop shortcuts and an uninstall
// registry entry. Supports silent install and uninstall for automation.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <shellapi.h>
#include <tlhelp32.h>
#include <objbase.h>
#include <cwchar>
#include <cstdio>
#include <cstdarg>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "ole32.lib")

static const wchar_t* kAppName = L"BlockFlow";
static const wchar_t* kDisplay = L"BlockFlow 1.0.0 (Release)";
static const wchar_t* kUninstallKey =
    L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\BlockFlow";

// ---------------------------------------------------------------- logging
static std::wstring g_logPath;

static void logf(const wchar_t* fmt, ...) {
    wchar_t buf[2048];
    va_list ap;
    va_start(ap, fmt);
    vswprintf(buf, 2048, fmt, ap);
    va_end(ap);

    if (g_logPath.empty()) {
        wchar_t tmp[MAX_PATH];
        GetTempPathW(MAX_PATH, tmp);
        g_logPath = std::wstring(tmp) + L"BlockFlowSetup.log";
    }
    FILE* fp = _wfopen(g_logPath.c_str(), L"a");
    if (fp) {
        fwprintf(fp, L"%ls\n", buf);
        fclose(fp);
    }
    OutputDebugStringW(buf);
}

// ---------------------------------------------------------------- helpers
static bool dirExists(const std::wstring& p) {
    DWORD a = GetFileAttributesW(p.c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

static bool ensureDir(const std::wstring& p) {
    if (dirExists(p)) return true;
    return CreateDirectoryW(p.c_str(), NULL) != FALSE;
}

static std::wstring tempPath() {
    wchar_t buf[MAX_PATH];
    GetTempPathW(MAX_PATH, buf);
    return std::wstring(buf);
}

static std::wstring getExeDir() {
    wchar_t buf[MAX_PATH];
    GetModuleFileNameW(NULL, buf, MAX_PATH);
    PathRemoveFileSpecW(buf);
    return std::wstring(buf);
}

static bool extractResourceToFile(HMODULE hMod, LPCWSTR name,
                                  const std::wstring& path) {
    HRSRC hRes = FindResourceW(hMod, name, RT_RCDATA);
    if (!hRes) { logf(L"FindResource failed"); return false; }
    HGLOBAL hGlobal = LoadResource(hMod, hRes);
    if (!hGlobal) { logf(L"LoadResource failed"); return false; }
    DWORD size = SizeofResource(hMod, hRes);
    LPVOID data = LockResource(hGlobal);
    if (!data || size == 0) { logf(L"empty resource"); return false; }

    HANDLE hFile = CreateFileW(path.c_str(), GENERIC_WRITE, 0, NULL,
                               CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hFile == INVALID_HANDLE_VALUE) { logf(L"CreateFile failed for CAB temp"); return false; }
    DWORD written = 0;
    BOOL ok = WriteFile(hFile, data, size, &written, NULL);
    CloseHandle(hFile);
    if (!ok || written != size) { logf(L"WriteFile failed"); return false; }
    logf(L"extracted CAB resource: %lu bytes", size);
    return true;
}

static int runProcess(const std::wstring& cmd, const std::wstring& cwd) {
    STARTUPINFOW si;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi;
    ZeroMemory(&pi, sizeof(pi));
    std::vector<wchar_t> buf(cmd.begin(), cmd.end());
    buf.push_back(L'\0');
    BOOL ok = CreateProcessW(NULL, buf.data(), NULL, NULL, TRUE,
                             0, NULL, cwd.empty() ? NULL : cwd.c_str(),
                             &si, &pi);
    if (!ok) { logf(L"CreateProcess failed: %lu", GetLastError()); return -1; }
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return (int)code;
}

static bool createShortcut(const std::wstring& linkPath,
                           const std::wstring& target,
                           const std::wstring& desc) {
    CoInitialize(NULL);
    IShellLinkW* pShellLink = NULL;
    HRESULT hr = CoCreateInstance(CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER,
                                  IID_IShellLinkW, (void**)&pShellLink);
    if (SUCCEEDED(hr)) {
        pShellLink->SetPath(target.c_str());
        pShellLink->SetWorkingDirectory(getExeDir().c_str());
        pShellLink->SetDescription(desc.c_str());
        IPersistFile* pPersist = NULL;
        hr = pShellLink->QueryInterface(IID_IPersistFile, (void**)&pPersist);
        if (SUCCEEDED(hr)) {
            hr = pPersist->Save(linkPath.c_str(), TRUE);
            pPersist->Release();
        }
        pShellLink->Release();
    }
    CoUninitialize();
    return SUCCEEDED(hr);
}

static void removeFileIfExists(const std::wstring& p) {
    DWORD a = GetFileAttributesW(p.c_str());
    if (a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY))
        DeleteFileW(p.c_str());
}

static void readRegString(HKEY root, const wchar_t* key,
                          const wchar_t* name, std::wstring& out) {
    HKEY hKey = NULL;
    if (RegOpenKeyExW(root, key, 0, KEY_READ, &hKey) != ERROR_SUCCESS) return;
    wchar_t buf[1024];
    DWORD size = sizeof(buf);
    DWORD type = 0;
    LONG r = RegQueryValueExW(hKey, name, NULL, &type, (LPBYTE)buf, &size);
    if (r == ERROR_SUCCESS && type == REG_SZ) {
        out.assign(buf, size / sizeof(wchar_t));
        if (!out.empty() && out.back() == L'\0') out.pop_back();
    }
    RegCloseKey(hKey);
}

// ---------------------------------------------------------------- install
static bool writeUninstallEntry(const std::wstring& installDir,
                                const std::wstring& setupExe) {
    HKEY hKey = NULL;
    LONG r = RegCreateKeyExW(HKEY_LOCAL_MACHINE, kUninstallKey, 0, NULL,
                             REG_OPTION_NON_VOLATILE, KEY_WRITE, NULL,
                             &hKey, NULL);
    if (r != ERROR_SUCCESS) {
        // Fall back to HKCU when not elevated.
        r = RegCreateKeyExW(HKEY_CURRENT_USER, kUninstallKey, 0, NULL,
                            REG_OPTION_NON_VOLATILE, KEY_WRITE, NULL,
                            &hKey, NULL);
        if (r != ERROR_SUCCESS) return false;
    }
    auto setSz = [&](const wchar_t* name, const std::wstring& val) {
        RegSetValueExW(hKey, name, 0, REG_SZ, (const BYTE*)val.c_str(),
                       (DWORD)((val.size() + 1) * sizeof(wchar_t)));
    };
    setSz(L"DisplayName", kDisplay);
    setSz(L"DisplayVersion", L"1.0.0");
    setSz(L"Publisher", L"BlockFlow");
    setSz(L"InstallLocation", installDir);
    setSz(L"UninstallString", L"\"" + setupExe + L"\" /U");
    setSz(L"QuietUninstallString", L"\"" + setupExe + L"\" /U /S");
    DWORD one = 1;
    RegSetValueExW(hKey, L"NoModify", 0, REG_DWORD, (const BYTE*)&one, sizeof(one));
    RegSetValueExW(hKey, L"NoRepair", 0, REG_DWORD, (const BYTE*)&one, sizeof(one));
    RegCloseKey(hKey);
    return true;
}

static bool install(const std::wstring& targetArg, bool silent) {
    logf(L"=== install begin ===");

    // Resolve target directory.
    std::wstring target = targetArg;
    if (target.empty()) {
        wchar_t pf[MAX_PATH];
        SHGetFolderPathW(NULL, CSIDL_PROGRAM_FILES, NULL, 0, pf);
        target = std::wstring(pf) + L"\\BlockFlow";
    }
    while (target.size() > 3 && target.back() == L'\\') target.pop_back();
    logf(L"target: %ls", target.c_str());

    if (!ensureDir(target)) { logf(L"cannot create target dir"); return false; }

    // Extract embedded CAB to a temp file.
    const std::wstring cabTemp = tempPath() + L"BlockFlow-payload.cab";
    if (!extractResourceToFile(GetModuleHandleW(NULL), MAKEINTRESOURCEW(1), cabTemp)) {
        return false;
    }

    // Extract CAB contents into target directory (extrac32 runs with cwd=target).
    wchar_t sysdir[MAX_PATH];
    GetSystemDirectoryW(sysdir, MAX_PATH);
    std::wstring cmd = L"\"" + std::wstring(sysdir) + L"\\extrac32.exe\" /E /Y \"" + cabTemp + L"\"";
    logf(L"extract cmd: %ls", cmd.c_str());
    int code = runProcess(cmd, target);
    removeFileIfExists(cabTemp);
    if (code != 0) { logf(L"extrac32 failed: %d", code); return false; }

    const std::wstring exePath = target + L"\\BlockFlow.exe";
    if (GetFileAttributesW(exePath.c_str()) == INVALID_FILE_ATTRIBUTES) {
        logf(L"BlockFlow.exe missing after extract");
        return false;
    }

    // Shortcuts. Use COMMON locations so every user sees them (install runs elevated).
    wchar_t desktop[MAX_PATH], programs[MAX_PATH];
    SHGetFolderPathW(NULL, CSIDL_COMMON_DESKTOPDIRECTORY, NULL, 0, desktop);
    SHGetFolderPathW(NULL, CSIDL_COMMON_PROGRAMS, NULL, 0, programs);
    std::wstring startMenuDir = std::wstring(programs) + L"\\BlockFlow";
    ensureDir(startMenuDir);

    bool ok1 = createShortcut(startMenuDir + L"\\BlockFlow.lnk", exePath, L"BlockFlow 1.0.0 IDE");
    bool ok2 = createShortcut(std::wstring(desktop) + L"\\BlockFlow.lnk", exePath, L"BlockFlow 1.0.0 IDE");
    logf(L"shortcuts: start=%d desktop=%d", ok1, ok2);

    // Uninstall registry entry (setup.exe is expected beside this installer).
    std::wstring setupExe;
    {
        wchar_t self[MAX_PATH];
        GetModuleFileNameW(NULL, self, MAX_PATH);
        setupExe = self;
    }
    bool reg = writeUninstallEntry(target, setupExe);
    logf(L"uninstall entry: %d", reg);

    logf(L"=== install done ===");
    if (!silent) {
        MessageBoxW(NULL,
            (L"BlockFlow 1.0.0 安装完成。\n\n安装目录：\n" + target +
             L"\n\n已创建开始菜单与桌面快捷方式。").c_str(),
            L"BlockFlow 安装", MB_OK | MB_ICONINFORMATION);
    }
    return true;
}

// ---------------------------------------------------------------- uninstall
static void removeTree(const std::wstring& dir) {
    std::wstring pattern = dir + L"\\*";
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pattern.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
        std::wstring full = dir + L"\\" + fd.cFileName;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            removeTree(full);
        } else {
            DeleteFileW(full.c_str());
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    RemoveDirectoryW(dir.c_str());
}

/* 卸载时若 IDE 仍在运行, 其 DLL 会被占用导致目录删不干净。
   先结束同名进程, 再清理文件。 */
static void killRunningApp() {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return;
    PROCESSENTRY32W pe;
    pe.dwSize = sizeof(pe);
    if (Process32FirstW(snap, &pe)) {
        do {
            if (_wcsicmp(pe.szExeFile, L"BlockFlow.exe") == 0) {
                HANDLE h = OpenProcess(PROCESS_TERMINATE, FALSE, pe.th32ProcessID);
                if (h) { TerminateProcess(h, 0); CloseHandle(h); }
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    /* 进程刚被 TerminateProcess 时其映像文件仍被短暂锁定, 需等它释放。 */
    Sleep(1500);
}

static bool uninstall(bool silent) {
    logf(L"=== uninstall begin ===");
    killRunningApp();

    std::wstring installDir;
    readRegString(HKEY_LOCAL_MACHINE, kUninstallKey, L"InstallLocation", installDir);
    if (installDir.empty())
        readRegString(HKEY_CURRENT_USER, kUninstallKey, L"InstallLocation", installDir);

    // Remove shortcuts from common locations (matching install).
    wchar_t desktop[MAX_PATH], programs[MAX_PATH];
    SHGetFolderPathW(NULL, CSIDL_COMMON_DESKTOPDIRECTORY, NULL, 0, desktop);
    SHGetFolderPathW(NULL, CSIDL_COMMON_PROGRAMS, NULL, 0, programs);
    removeFileIfExists(std::wstring(desktop) + L"\\BlockFlow.lnk");
    std::wstring startMenuDir = std::wstring(programs) + L"\\BlockFlow";
    removeFileIfExists(startMenuDir + L"\\BlockFlow.lnk");
    RemoveDirectoryW(startMenuDir.c_str());

    // Remove registry entries from both hives.
    RegDeleteTreeW(HKEY_LOCAL_MACHINE, kUninstallKey);
    RegDeleteTreeW(HKEY_CURRENT_USER, kUninstallKey);

    if (!installDir.empty()) {
        logf(L"removing: %ls", installDir.c_str());
        removeTree(installDir);
    }

    logf(L"=== uninstall done ===");
    if (!silent)
        MessageBoxW(NULL, L"BlockFlow 已卸载。", L"BlockFlow 卸载", MB_OK | MB_ICONINFORMATION);
    return true;
}

// ---------------------------------------------------------------- entry
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    bool silent = false, doUninstall = false;
    std::wstring target;

    for (int i = 1; i < argc; ++i) {
        std::wstring a = argv[i];
        if (a == L"/S" || a == L"/s" || a == L"-s") silent = true;
        else if (a == L"/U" || a == L"/u" || a == L"-u") doUninstall = true;
        else if (a.rfind(L"/DIR=", 0) == 0 || a.rfind(L"/dir=", 0) == 0)
            target = a.substr(a.find(L'=') + 1);
    }
    LocalFree(argv);

    bool ok = doUninstall ? uninstall(silent) : install(target, silent);

    if (!ok && !silent)
        MessageBoxW(NULL, L"安装/卸载失败，详情见日志。", L"BlockFlow", MB_OK | MB_ICONERROR);
    return ok ? 0 : 1;
}
