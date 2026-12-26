@echo off
setlocal DisableDelayedExpansion
set "PP_OLDCP="
for /f "tokens=2 delims=:" %%C in ('chcp') do set "PP_OLDCP=%%C"
chcp 65001 >nul
set "PP_PS=%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe"
if defined PROCESSOR_ARCHITEW6432 set "PP_PS=%SystemRoot%\Sysnative\WindowsPowerShell\v1.0\powershell.exe"
set "PP_ENTRY=%~dp0scripts\uninstall.ps1"
if not exist "%PP_ENTRY%" set "PP_ENTRY="
if not exist "%~dp0scripts\package-common.ps1" set "PP_ENTRY="
rem Parse the UTF-8 prompts before starting PowerShell. Otherwise cmd can resume mid-character.
setlocal EnableDelayedExpansion
(
    if defined PP_ENTRY (
        "!PP_PS!" -NoProfile -ExecutionPolicy Bypass -File "!PP_ENTRY!"
        set "PP_RESULT=!ERRORLEVEL!"
    ) else (
        echo 缺少卸载脚本。请完整解压安装包，并保留 scripts 文件夹。
        set "PP_RESULT=1"
    )
    if not "!PP_RESULT!"=="0" echo 如需帮助，请查看 README.txt 中的常见问题。
    echo.
    echo 按任意键关闭此窗口。
    pause >nul
    if defined PP_OLDCP chcp %PP_OLDCP% >nul
    exit /b !PP_RESULT!
)
