#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wchar.h>

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "shell32.lib")

typedef LONG(WINAPI *PFN_RtlGetVersion)(OSVERSIONINFOW *lpVersionInformation);
typedef BOOL(WINAPI *PFN_IsWow64Process)(HANDLE hProcess, PBOOL Wow64Process);
typedef BOOL(WINAPI *PFN_InstallLayoutOrTip)(LPCWSTR psz, DWORD dwFlags);

static BOOL is_console_handle(HANDLE h) {
    DWORD mode = 0;
    return (h != NULL && h != INVALID_HANDLE_VALUE && GetConsoleMode(h, &mode));
}

static void print_w(WORD color, const wchar_t *text) {
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD len = (DWORD)wcslen(text);
    if (hOut == NULL || hOut == INVALID_HANDLE_VALUE || len == 0) {
        return;
    }

    if (is_console_handle(hOut)) {
        CONSOLE_SCREEN_BUFFER_INFO csbi;
        BOOL hasInfo = GetConsoleScreenBufferInfo(hOut, &csbi);
        if (color != 0 && hasInfo) {
            SetConsoleTextAttribute(hOut, color);
        }
        DWORD written = 0;
        WriteConsoleW(hOut, text, len, &written, NULL);
        if (color != 0 && hasInfo) {
            SetConsoleTextAttribute(hOut, csbi.wAttributes);
        }
    } else {
        int utf8Len = WideCharToMultiByte(CP_UTF8, 0, text, (int)len, NULL, 0, NULL, NULL);
        if (utf8Len > 0) {
            char *buf = (char *)HeapAlloc(GetProcessHeap(), 0, (SIZE_T)utf8Len);
            if (buf != NULL) {
                DWORD written = 0;
                WideCharToMultiByte(CP_UTF8, 0, text, (int)len, buf, utf8Len, NULL, NULL);
                WriteFile(hOut, buf, (DWORD)utf8Len, &written, NULL);
                HeapFree(GetProcessHeap(), 0, buf);
            }
        }
    }
}

static BOOL get_real_os_version(OSVERSIONINFOW *ovi) {
    ZeroMemory(ovi, sizeof(*ovi));
    ovi->dwOSVersionInfoSize = sizeof(*ovi);

    HMODULE hNtDll = GetModuleHandleW(L"ntdll.dll");
    if (hNtDll != NULL) {
        PFN_RtlGetVersion pRtlGetVersion =
            (PFN_RtlGetVersion)(void *)GetProcAddress(hNtDll, "RtlGetVersion");
        if (pRtlGetVersion != NULL && pRtlGetVersion(ovi) == 0) {
            return TRUE;
        }
    }

#pragma warning(push)
#pragma warning(disable : 4996)
    return GetVersionExW(ovi);
#pragma warning(pop)
}

static BOOL is_running_wow64(void) {
    HMODULE hKernel = GetModuleHandleW(L"kernel32.dll");
    if (hKernel == NULL) {
        return FALSE;
    }
    PFN_IsWow64Process pIsWow64 =
        (PFN_IsWow64Process)(void *)GetProcAddress(hKernel, "IsWow64Process");
    if (pIsWow64 == NULL) {
        return FALSE;
    }
    BOOL wow64 = FALSE;
    if (pIsWow64(GetCurrentProcess(), &wow64)) {
        return wow64;
    }
    return FALSE;
}

static void build_system_exe_path(const wchar_t *relPath, wchar_t *outBuf, DWORD outChars) {
    wchar_t winDir[MAX_PATH];
    UINT n = GetWindowsDirectoryW(winDir, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) {
        lstrcpynW(outBuf, relPath, (int)outChars);
        return;
    }

    if (is_running_wow64()) {
        wchar_t sysnativePath[MAX_PATH];
        _snwprintf_s(sysnativePath, MAX_PATH, _TRUNCATE, L"%s\\Sysnative\\%s", winDir, relPath);
        if (GetFileAttributesW(sysnativePath) != INVALID_FILE_ATTRIBUTES) {
            lstrcpynW(outBuf, sysnativePath, (int)outChars);
            return;
        }
    }

    _snwprintf_s(outBuf, outChars, _TRUNCATE, L"%s\\System32\\%s", winDir, relPath);
}

static BOOL preload_has_german(void) {
    HKEY hKey = NULL;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Keyboard Layout\\Preload", 0, KEY_READ, &hKey) != ERROR_SUCCESS) {
        return FALSE;
    }

    BOOL found = FALSE;
    DWORD idx = 0;
    for (;;) {
        wchar_t name[64];
        DWORD nameLen = 64;
        wchar_t data[64];
        DWORD dataBytes = sizeof(data);
        DWORD type = 0;

        LONG rc = RegEnumValueW(hKey, idx++, name, &nameLen, NULL, &type, (LPBYTE)data, &dataBytes);
        if (rc == ERROR_NO_MORE_ITEMS) {
            break;
        }
        if (rc == ERROR_SUCCESS && type == REG_SZ) {
            data[63] = L'\0';
            if (_wcsicmp(data, L"00000407") == 0) {
                found = TRUE;
                break;
            }
        }
    }

    RegCloseKey(hKey);
    return found;
}

static BOOL try_install_layout_or_tip(void) {
    wchar_t inputDllPath[MAX_PATH];
    wchar_t sysDir[MAX_PATH];
    if (GetSystemDirectoryW(sysDir, MAX_PATH) == 0) {
        return FALSE;
    }
    _snwprintf_s(inputDllPath, MAX_PATH, _TRUNCATE, L"%s\\input.dll", sysDir);

    HMODULE hInput = LoadLibraryW(inputDllPath);
    if (hInput == NULL) {
        return FALSE;
    }

    BOOL ok = FALSE;
    PFN_InstallLayoutOrTip pInstall =
        (PFN_InstallLayoutOrTip)(void *)GetProcAddress(hInput, "InstallLayoutOrTip");
    if (pInstall != NULL) {
        ok = pInstall(L"0407:00000407", 0);
    }
    FreeLibrary(hInput);
    return ok;
}

static BOOL run_process_wait(const wchar_t *exePath, wchar_t *cmdLine, DWORD timeoutMs, DWORD *outExitCode) {
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si));
    ZeroMemory(&pi, sizeof(pi));
    si.cb = sizeof(si);

    if (!CreateProcessW(exePath, cmdLine, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi)) {
        return FALSE;
    }

    DWORD waitRes = WaitForSingleObject(pi.hProcess, timeoutMs);
    DWORD exitCode = 1;
    if (waitRes == WAIT_OBJECT_0) {
        GetExitCodeProcess(pi.hProcess, &exitCode);
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);

    if (outExitCode != NULL) {
        *outExitCode = exitCode;
    }
    return (waitRes == WAIT_OBJECT_0);
}

static int add_win10_plus(void) {
    wchar_t psExe[MAX_PATH];
    build_system_exe_path(L"WindowsPowerShell\\v1.0\\powershell.exe", psExe, MAX_PATH);

    const wchar_t *psCmd =
        L"\"\" -NoProfile -ExecutionPolicy Bypass -Command \""
        L"try { "
        L"$ErrorActionPreference = 'Stop'; "
        L"$list = Get-WinUserLanguageList; "
        L"if ($null -eq $list) { "
        L"$list = New-WinUserLanguageList 'de-DE'; "
        L"Set-WinUserLanguageList -LanguageList $list -Force; "
        L"Write-Host '    [OK] 德语（德国）键盘添加成功！' -ForegroundColor Green; "
        L"Write-Host '    [*] 按 Win + 空格键 切换输入法。' -ForegroundColor Cyan; "
        L"exit 0 "
        L"}; "
        L"$de = $list | Where-Object { $_.LanguageTag -ieq 'de-DE' -or $_.LanguageTag -ilike 'de-DE-*' } | Select-Object -First 1; "
        L"if ($null -ne $de) { "
        L"if ($de.InputMethodTips -contains '0407:00000407') { "
        L"Write-Host '    [提示] 德语（德国）键盘布局已存在，无需重复添加。' -ForegroundColor Yellow; "
        L"exit 0 "
        L"}; "
        L"$de.InputMethodTips.Add('0407:00000407'); "
        L"Set-WinUserLanguageList -LanguageList $list -Force; "
        L"Write-Host '    [OK] 已为德语语言补全德语（德国）键盘布局！' -ForegroundColor Green; "
        L"Write-Host '    [*] 按 Win + 空格键 切换输入法。' -ForegroundColor Cyan; "
        L"exit 0 "
        L"}; "
        L"$newDe = New-WinUserLanguageList 'de-DE'; "
        L"$list.Add($newDe[0]); "
        L"Set-WinUserLanguageList -LanguageList $list -Force; "
        L"Write-Host '    [OK] 德语（德国）键盘添加成功！' -ForegroundColor Green; "
        L"Write-Host '    [*] 按 Win + 空格键 切换输入法。' -ForegroundColor Cyan; "
        L"exit 0 "
        L"} catch { "
        L"Write-Host ('    [X] PowerShell 执行失败: ' + $_.Exception.Message) -ForegroundColor Red; "
        L"exit 1 "
        L"}\"";

    size_t bufChars = wcslen(psExe) + wcslen(psCmd) + 8;
    wchar_t *cmdLine = (wchar_t *)HeapAlloc(GetProcessHeap(), 0, bufChars * sizeof(wchar_t));
    if (cmdLine == NULL) {
        print_w(FOREGROUND_RED | FOREGROUND_INTENSITY, L"    [X] 内存分配失败。\r\n");
        return 1;
    }

    _snwprintf_s(cmdLine, bufChars, _TRUNCATE, L"\"%s\"%s", psExe, psCmd + 2);

    DWORD exitCode = 1;
    BOOL ran = run_process_wait(psExe, cmdLine, 30000, &exitCode);
    HeapFree(GetProcessHeap(), 0, cmdLine);

    if (ran && exitCode == 0) {
        return 0;
    }

    print_w(FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_INTENSITY,
            L"    [提示] 正在尝试使用原生 input.dll 回退添加...\r\n");
    if (try_install_layout_or_tip()) {
        print_w(FOREGROUND_GREEN | FOREGROUND_INTENSITY,
                L"    [OK] 德语（德国）键盘布局添加成功！\r\n");
        print_w(FOREGROUND_GREEN | FOREGROUND_BLUE | FOREGROUND_INTENSITY,
                L"    [*] 按 Win + 空格键 切换输入法。\r\n");
        return 0;
    }

    print_w(FOREGROUND_RED | FOREGROUND_INTENSITY,
            L"    [X] 添加失败，请尝试以管理员身份运行或检查系统设置。\r\n");
    return 1;
}

static BOOL write_win7_xml(const wchar_t *xmlPath) {
    static const char kXml[] =
        "<gs:GlobalizationServices xmlns:gs=\"urn:longhornGlobalizationUnattend\">\r\n"
        "  <gs:UserList>\r\n"
        "    <gs:User UserID=\"Current\"/>\r\n"
        "  </gs:UserList>\r\n"
        "  <gs:InputPreferences>\r\n"
        "    <gs:InputLanguageID Action=\"add\" ID=\"0407:00000407\"/>\r\n"
        "  </gs:InputPreferences>\r\n"
        "</gs:GlobalizationServices>\r\n";

    HANDLE hFile = CreateFileW(xmlPath, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hFile == INVALID_HANDLE_VALUE) {
        return FALSE;
    }
    DWORD written = 0;
    BOOL ok = WriteFile(hFile, kXml, (DWORD)(sizeof(kXml) - 1), &written, NULL);
    CloseHandle(hFile);
    return (ok && written == (DWORD)(sizeof(kXml) - 1));
}

static BOOL add_preload_registry(void) {
    HKEY hKey = NULL;
    DWORD disp = 0;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Keyboard Layout\\Preload", 0, NULL,
                        REG_OPTION_NON_VOLATILE, KEY_READ | KEY_WRITE, NULL, &hKey, &disp) != ERROR_SUCCESS) {
        return FALSE;
    }

    DWORD maxIdx = 0;
    DWORD idx = 0;
    for (;;) {
        wchar_t name[64];
        DWORD nameLen = 64;
        DWORD type = 0;
        LONG rc = RegEnumValueW(hKey, idx++, name, &nameLen, NULL, &type, NULL, NULL);
        if (rc == ERROR_NO_MORE_ITEMS) {
            break;
        }
        if (rc == ERROR_SUCCESS && type == REG_SZ) {
            name[63] = L'\0';
            DWORD valNum = (DWORD)_wtoi(name);
            if (valNum > maxIdx) {
                maxIdx = valNum;
            }
        }
    }

    wchar_t nextName[32];
    _snwprintf_s(nextName, 32, _TRUNCATE, L"%lu", (unsigned long)(maxIdx + 1));

    const wchar_t kLayout[] = L"00000407";
    LONG setRc = RegSetValueExW(hKey, nextName, 0, REG_SZ,
                                (const BYTE *)kLayout, (DWORD)sizeof(kLayout));
    RegCloseKey(hKey);

    if (setRc == ERROR_SUCCESS) {
        LoadKeyboardLayoutW(L"00000407", KLF_ACTIVATE);
        return TRUE;
    }
    return FALSE;
}

static int add_win7_minus(DWORD majorVer) {
    if (preload_has_german()) {
        print_w(FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_INTENSITY,
                L"    [提示] 德语（德国）键盘布局已存在，无需重复添加。\r\n");
        return 0;
    }

    if (majorVer == 6) {
        wchar_t tempDir[MAX_PATH];
        DWORD n = GetTempPathW(MAX_PATH, tempDir);
        if (n > 0 && n < MAX_PATH - 32) {
            wchar_t xmlPath[MAX_PATH];
            _snwprintf_s(xmlPath, MAX_PATH, _TRUNCATE, L"%sdeu_tastatur_win7.xml", tempDir);
            if (write_win7_xml(xmlPath)) {
                wchar_t rundllExe[MAX_PATH];
                wchar_t cmdLine[MAX_PATH * 2];
                build_system_exe_path(L"rundll32.exe", rundllExe, MAX_PATH);
                _snwprintf_s(cmdLine, MAX_PATH * 2, _TRUNCATE,
                             L"\"%s\" shell32.dll,Control_RunDLL intl.cpl,,/f:\"%s\"",
                             rundllExe, xmlPath);

                DWORD exitCode = 0;
                run_process_wait(rundllExe, cmdLine, 10000, &exitCode);
                Sleep(500);
                DeleteFileW(xmlPath);
            }
        }
    }

    BOOL added = preload_has_german();
    if (!added) {
        if (try_install_layout_or_tip()) {
            added = preload_has_german();
        }
    }
    if (!added) {
        added = add_preload_registry();
    }

    if (added) {
        print_w(FOREGROUND_GREEN | FOREGROUND_INTENSITY,
                L"    [OK] 德语（德国）键盘添加成功！\r\n");
        print_w(FOREGROUND_GREEN | FOREGROUND_BLUE | FOREGROUND_INTENSITY,
                L"    [*] 使用 Alt + Shift 或 Ctrl + Shift 切换输入法。\r\n");
        print_w(FOREGROUND_GREEN | FOREGROUND_BLUE | FOREGROUND_INTENSITY,
                L"    [*] 若语言栏未立即显示，注销或重启后即可生效。\r\n");
        return 0;
    }

    print_w(FOREGROUND_RED | FOREGROUND_INTENSITY,
            L"    [X] 添加失败，请尝试以管理员身份运行或检查系统权限。\r\n");
    return 1;
}

static void wait_before_exit(void) {
    HANDLE hIn = GetStdHandle(STD_INPUT_HANDLE);
    if (!is_console_handle(hIn)) {
        return;
    }

    print_w(0, L"\r\n    按任意键关闭，或等待 5 秒后自动退出...\r\n");
    FlushConsoleInputBuffer(hIn);

    DWORD startTick = GetTickCount();
    for (;;) {
        DWORD elapsed = GetTickCount() - startTick;
        if (elapsed >= 5000) {
            break;
        }
        DWORD waitRes = WaitForSingleObject(hIn, 5000 - elapsed);
        if (waitRes != WAIT_OBJECT_0) {
            break;
        }
        INPUT_RECORD rec;
        DWORD readCount = 0;
        if (!ReadConsoleInputW(hIn, &rec, 1, &readCount) || readCount == 0) {
            break;
        }
        if (rec.EventType == KEY_EVENT && rec.Event.KeyEvent.bKeyDown) {
            break;
        }
    }
}

int wmain(void) {
    SetConsoleTitleW(L"德语(德国)键盘添加工具");

    print_w(FOREGROUND_GREEN | FOREGROUND_INTENSITY,
            L"\r\n    ================================================\r\n"
            L"       德语(德国)键盘布局添加工具 (Win7- / Win10+)\r\n"
            L"       @SorakageMO\r\n"
            L"    ================================================\r\n\r\n");

    OSVERSIONINFOW ovi;
    if (!get_real_os_version(&ovi)) {
        print_w(FOREGROUND_RED | FOREGROUND_INTENSITY,
                L"    [X] 无法获取 Windows 系统版本。\r\n");
        wait_before_exit();
        return 1;
    }

    BOOL isModern = FALSE;
    const wchar_t *osDesc = L"未知版本";
    if (ovi.dwMajorVersion >= 10) {
        isModern = TRUE;
        osDesc = (ovi.dwBuildNumber >= 22000)
                     ? L"Windows 11 (Windows 10+)"
                     : L"Windows 10 (Windows 10+)";
    } else if (ovi.dwMajorVersion == 6 && ovi.dwMinorVersion >= 2) {
        isModern = TRUE;
        osDesc = (ovi.dwMinorVersion >= 3)
                     ? L"Windows 8.1 (支持现代语言 API)"
                     : L"Windows 8 (支持现代语言 API)";
    } else if (ovi.dwMajorVersion == 6 && ovi.dwMinorVersion == 1) {
        osDesc = L"Windows 7 (Windows 7-)";
    } else if (ovi.dwMajorVersion == 6 && ovi.dwMinorVersion == 0) {
        osDesc = L"Windows Vista (Windows 7-)";
    } else {
        osDesc = L"Windows XP / 早期版本 (Windows 7-)";
    }

    wchar_t verLine[256];
    _snwprintf_s(verLine, 256, _TRUNCATE,
                 L"    [*] 系统版本: %lu.%lu.%lu\r\n"
                 L"    [*] 识别结果: %s\r\n\r\n"
                 L"    正在添加德语（德国）键盘布局 [de-DE / 00000407]...\r\n\r\n",
                 (unsigned long)ovi.dwMajorVersion,
                 (unsigned long)ovi.dwMinorVersion,
                 (unsigned long)ovi.dwBuildNumber,
                 osDesc);
    print_w(FOREGROUND_GREEN | FOREGROUND_INTENSITY, verLine);

    int rc = isModern ? add_win10_plus() : add_win7_minus(ovi.dwMajorVersion);
    wait_before_exit();
    return rc;
}
