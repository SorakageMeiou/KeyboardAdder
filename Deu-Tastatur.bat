@echo off
title 德语键盘添加工具
mode con: cols=60 lines=20
color 0A

echo.
echo    ============================
echo       Win10/11德语键盘布局添加工具
echo       @SorakageMO
echo    ============================
echo.
echo    正在执行添加操作...
echo.

PowerShell -NoProfile -ExecutionPolicy Bypass -Command "try { if ((Get-WinUserLanguageList).LanguageTag -contains 'de-DE') { Write-Host '德语键盘布局已存在！' -ForegroundColor Yellow; timeout /t 5; exit } $List = Get-WinUserLanguageList; $List.Add('de-DE'); Set-WinUserLanguageList -LanguageList $List -Force; Write-Host '? 德语键盘添加成功！' -ForegroundColor Green; Write-Host '? 使用 Win+空格键 切换输入法' -ForegroundColor Green } catch { Write-Host '? 错误: ' -ForegroundColor Red -NoNewline; Write-Host $_.Exception.Message }"

echo.
echo    窗口将在5秒后自动关闭...
timeout /t 5 >nul