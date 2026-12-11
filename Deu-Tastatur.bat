@echo off
setlocal EnableExtensions EnableDelayedExpansion
title 德语(德国)键盘添加工具
mode con: cols=64 lines=22
color 0A

echo.
echo    ================================================
echo       德语(德国)键盘布局添加工具 (Win7- / Win10+)
echo       @SorakageMO
echo    ================================================
echo.

:: ---- 1. 检测 Windows 版本 ----
set "OS_VER="
for /f "tokens=2 delims=[]" %%a in ('ver') do (
    for %%b in (%%a) do set "OS_VER=%%b"
)

set "VER_MAJ=0"
set "VER_MIN=0"
set "VER_BLD=0"
for /f "tokens=1,2,3 delims=." %%i in ("%OS_VER%") do (
    if not "%%i"=="" set "VER_MAJ=%%i"
    if not "%%j"=="" set "VER_MIN=%%j"
    if not "%%k"=="" set "VER_BLD=%%k"
)

set "REG_MAJ="
for /f "tokens=3" %%a in ('reg query "HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion" /v CurrentMajorVersionNumber 2^>nul ^| findstr /i "CurrentMajorVersionNumber"') do (
    set /a "REG_MAJ=%%a" 2>nul
)
if defined REG_MAJ if !REG_MAJ! GEQ 10 set "VER_MAJ=!REG_MAJ!"

set "IS_WIN10_PLUS=0"
set "OS_TYPE=未知版本"
if !VER_MAJ! GEQ 10 (
    set "IS_WIN10_PLUS=1"
    if !VER_BLD! GEQ 22000 (
        set "OS_TYPE=Windows 11 (Windows 10+)"
    ) else (
        set "OS_TYPE=Windows 10 (Windows 10+)"
    )
) else if !VER_MAJ! EQU 6 (
    if !VER_MIN! GEQ 2 (
        set "IS_WIN10_PLUS=1"
        set "OS_TYPE=Windows 8 / 8.1 (支持现代语言 API)"
    ) else if !VER_MIN! EQU 1 (
        set "OS_TYPE=Windows 7 (Windows 7-)"
    ) else (
        set "OS_TYPE=Windows Vista (Windows 7-)"
    )
) else (
    set "OS_TYPE=Windows XP / 早期版本 (Windows 7-)"
)

echo    [*] 系统版本: !OS_VER!
echo    [*] 识别结果: !OS_TYPE!
echo.
echo    正在添加德语（德国）键盘布局 [de-DE / 00000407]...
echo.

if "!IS_WIN10_PLUS!"=="1" goto :ADD_WIN10_PLUS
goto :ADD_WIN7_MINUS

:ADD_WIN10_PLUS
setlocal DisableDelayedExpansion
set "PS_EXE=%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe"
if not exist "%PS_EXE%" set "PS_EXE=powershell.exe"
"%PS_EXE%" -NoProfile -ExecutionPolicy Bypass -Command "try { $ErrorActionPreference = 'Stop'; $list = Get-WinUserLanguageList; if ($null -eq $list) { $list = New-WinUserLanguageList 'de-DE'; Set-WinUserLanguageList -LanguageList $list -Force; Write-Host '    [OK] 德语（德国）键盘添加成功！' -ForegroundColor Green; Write-Host '    [*] 按 Win + 空格键 切换输入法。' -ForegroundColor Cyan; exit 0 }; $de = $list | Where-Object { $_.LanguageTag -ieq 'de-DE' -or $_.LanguageTag -ilike 'de-DE-*' } | Select-Object -First 1; if ($null -ne $de) { if ($de.InputMethodTips -contains '0407:00000407') { Write-Host '    [提示] 德语（德国）键盘布局已存在，无需重复添加。' -ForegroundColor Yellow; exit 0 }; $de.InputMethodTips.Add('0407:00000407'); Set-WinUserLanguageList -LanguageList $list -Force; Write-Host '    [OK] 已为德语语言补全德语（德国）键盘布局！' -ForegroundColor Green; Write-Host '    [*] 按 Win + 空格键 切换输入法。' -ForegroundColor Cyan; exit 0 }; $newDe = New-WinUserLanguageList 'de-DE'; $list.Add($newDe[0]); Set-WinUserLanguageList -LanguageList $list -Force; Write-Host '    [OK] 德语（德国）键盘添加成功！' -ForegroundColor Green; Write-Host '    [*] 按 Win + 空格键 切换输入法。' -ForegroundColor Cyan; exit 0 } catch { Write-Host ('    [X] 添加失败: ' + $_.Exception.Message) -ForegroundColor Red; exit 1 }"
endlocal
goto :FINISH

:ADD_WIN7_MINUS
set "ALREADY_EXIST=0"
for /f "tokens=1,2,*" %%a in ('reg query "HKCU\Keyboard Layout\Preload" 2^>nul') do (
    if /i "%%c"=="00000407" set "ALREADY_EXIST=1"
)
if "!ALREADY_EXIST!"=="1" (
    echo    [提示] 德语（德国）键盘布局已存在，无需重复添加。
    goto :FINISH
)

:: 优先使用 Windows 7/Vista 原生 intl.cpl 无人值守配置文件，可即时刷新语言栏
if !VER_MAJ! EQU 6 (
    set "XML_FILE=%TEMP%\deu_tastatur_win7.xml"
    (
        echo ^<gs:GlobalizationServices xmlns:gs="urn:longhornGlobalizationUnattend"^>
        echo   ^<gs:UserList^>
        echo     ^<gs:User UserID="Current"/^>
        echo   ^</gs:UserList^>
        echo   ^<gs:InputPreferences^>
        echo     ^<gs:InputLanguageID Action="add" ID="0407:00000407"/^>
        echo   ^</gs:InputPreferences^>
        echo ^</gs:GlobalizationServices^>
    ) > "!XML_FILE!"
    control.exe intl.cpl,, /f:"!XML_FILE!"
    ping -n 3 127.0.0.1 >nul
    if exist "!XML_FILE!" del /f /q "!XML_FILE!" >nul 2>&1
)

:: 检查是否已写入 Preload；如未写入（如 XP 或精简版系统），使用注册表写入
set "ADD_OK=0"
for /f "tokens=1,2,*" %%a in ('reg query "HKCU\Keyboard Layout\Preload" 2^>nul') do (
    if /i "%%c"=="00000407" set "ADD_OK=1"
)

if "!ADD_OK!"=="0" (
    set "MAX_IDX=0"
    for /f "tokens=1,2,*" %%a in ('reg query "HKCU\Keyboard Layout\Preload" 2^>nul') do (
        if /i "%%b"=="REG_SZ" (
            set "CUR_IDX="
            set /a "CUR_IDX=%%a" 2>nul
            if defined CUR_IDX if !CUR_IDX! GTR !MAX_IDX! set "MAX_IDX=!CUR_IDX!"
        )
    )
    set /a "NEXT_IDX=MAX_IDX+1"
    reg add "HKCU\Keyboard Layout\Preload" /v "!NEXT_IDX!" /t REG_SZ /d "00000407" /f >nul 2>&1
    if !errorlevel! EQU 0 set "ADD_OK=1"
)

if "!ADD_OK!"=="1" (
    echo    [OK] 德语（德国）键盘添加成功！
    echo    [*] 使用 Alt + Shift 或 Ctrl + Shift 切换输入法。
    echo    [*] 若语言栏未立即显示，注销或重启后即可生效。
) else (
    echo    [X] 添加失败，请尝试以管理员身份运行或检查系统权限。
)
goto :FINISH

:FINISH
echo.
echo    窗口将在 5 秒后自动关闭...
if exist "%SystemRoot%\System32\timeout.exe" (
    timeout /t 5 >nul 2>&1
) else (
    ping -n 6 127.0.0.1 >nul
)
endlocal
