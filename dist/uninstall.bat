@echo off
setlocal
chcp 65001 >nul
cd /d "%~dp0"

:: Request Administrator privileges
net session >nul 2>&1
if %errorLevel% neq 0 (
    echo [ModelPeek] 请求管理员提权运行卸载程序...
    powershell -NoProfile -ExecutionPolicy Bypass -Command "Start-Process cmd.exe -ArgumentList '/c \"\"%~f0\"\"' -Verb RunAs"
    exit /b
)

:: If native GUI uninstaller exists, delegate to it
if exist "%~dp0ModelPeekUninstall.exe" (
    start "" "%~dp0ModelPeekUninstall.exe"
    exit /b
)

echo ========================================================
echo       ModelPeek 3D/CAD 预览扩展 - 彻底卸载向导
echo ========================================================
echo.

set /p CONFIRM="是否确定彻底卸载 ModelPeek 并清理所有相关文件与关联？(Y/N): "
if /i "%CONFIRM%" neq "Y" (
    echo 取消卸载。
    pause
    exit /b
)

echo.
echo [1/5] 正在终止相关进程...
taskkill /f /im prevhost.exe >nul 2>&1
taskkill /f /im ModelPeekWorker.exe >nul 2>&1
taskkill /f /im ModelPeekSettings.exe >nul 2>&1

echo [2/5] 正在注销 64 位 COM 资源管理器扩展...
if exist "%~dp0ModelPeekExtension.dll" (
    regsvr32.exe /u /s "%~dp0ModelPeekExtension.dll"
)

echo [3/5] 正在安全清理 ModelPeek 注册表关联与控制面板卸载项...
reg delete "HKLM\Software\Microsoft\Windows\CurrentVersion\Uninstall\ModelPeek" /f >nul 2>&1
reg delete "HKLM\Software\Classes\CLSID\{B5A5C70A-7023-41E9-8CE9-B943B7B3E31A}" /f >nul 2>&1
reg delete "HKLM\Software\Classes\CLSID\{8888E441-A88B-4B9F-8408-A4BD114B3E01}" /f >nul 2>&1
reg delete "HKCU\Software\Classes\CLSID\{B5A5C70A-7023-41E9-8CE9-B943B7B3E31A}" /f >nul 2>&1
reg delete "HKCU\Software\Classes\CLSID\{8888E441-A88B-4B9F-8408-A4BD114B3E01}" /f >nul 2>&1
reg delete "HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\PreviewHandlers" /v "{8888E441-A88B-4B9F-8408-A4BD114B3E01}" /f >nul 2>&1
reg delete "HKCU\SOFTWARE\Microsoft\Windows\CurrentVersion\PreviewHandlers" /v "{8888E441-A88B-4B9F-8408-A4BD114B3E01}" /f >nul 2>&1

powershell -NoProfile -ExecutionPolicy Bypass -Command "$thumb='{B5A5C70A-7023-41E9-8CE9-B943B7B3E31A}'; $prev='{8888E441-A88B-4B9F-8408-A4BD114B3E01}'; $tKey='{e357fccd-a995-4576-b01f-234630154e96}'; $pKey='{8895b1c6-b41f-4c1c-a562-0d564250836f}'; $exts=@('.step','.stp','.iges','.igs','.brep','.brp','.dxf','.stl','.obj','.3mf','.glb','.gltf','.fbx','.ply','.pcd','.gcode','.dae','.3ds'); function Remove-IfOurs($path,$expected){ if(Test-Path -LiteralPath $path){ $v=(Get-ItemProperty -LiteralPath $path -ErrorAction SilentlyContinue).'(default)'; if($v -and $v.ToLower() -eq $expected.ToLower()){ Remove-Item -LiteralPath $path -Recurse -Force -ErrorAction SilentlyContinue } } }; foreach($ext in $exts){ $pids=New-Object System.Collections.Generic.HashSet[string]; foreach($root in @('HKLM:','HKCU:')){ $def=(Get-ItemProperty -LiteralPath ($root+'\Software\Classes\'+$ext) -ErrorAction SilentlyContinue).'(default)'; if($def){ [void]$pids.Add($def) } }; $uc='HKCU:\Software\Microsoft\Windows\CurrentVersion\Explorer\FileExts\'+$ext+'\UserChoice'; if(Test-Path -LiteralPath $uc){ $up=(Get-ItemProperty -LiteralPath $uc -ErrorAction SilentlyContinue).ProgId; if($up){ [void]$pids.Add($up) } }; $ow='HKCU:\Software\Microsoft\Windows\CurrentVersion\Explorer\FileExts\'+$ext+'\OpenWithProgids'; if(Test-Path -LiteralPath $ow){ $props=(Get-Item -LiteralPath $ow -ErrorAction SilentlyContinue).Property; foreach($pr in $props){ if($pr){ [void]$pids.Add($pr) } } }; foreach($root in @('HKLM:','HKCU:')){ Remove-IfOurs ($root+'\Software\Classes\'+$ext+'\ShellEx\'+$tKey) $thumb; Remove-IfOurs ($root+'\Software\Classes\'+$ext+'\ShellEx\'+$pKey) $prev; foreach($pid in $pids){ Remove-IfOurs ($root+'\Software\Classes\'+$pid+'\ShellEx\'+$tKey) $thumb; Remove-IfOurs ($root+'\Software\Classes\'+$pid+'\ShellEx\'+$pKey) $prev } } }" >nul 2>&1

echo [4/5] 正在删除桌面、开始菜单快捷方式与用户缓存...
del /f /q "%ProgramData%\Microsoft\Windows\Start Menu\Programs\ModelPeek\*.lnk" >nul 2>&1
rmdir /s /q "%ProgramData%\Microsoft\Windows\Start Menu\Programs\ModelPeek" >nul 2>&1
del /f /q "%APPDATA%\Microsoft\Windows\Start Menu\Programs\ModelPeek\*.lnk" >nul 2>&1
rmdir /s /q "%APPDATA%\Microsoft\Windows\Start Menu\Programs\ModelPeek" >nul 2>&1
del /f /q "%PUBLIC%\Desktop\ModelPeek 控制中心.lnk" >nul 2>&1
del /f /q "%USERPROFILE%\Desktop\ModelPeek 控制中心.lnk" >nul 2>&1
rmdir /s /q "%LOCALAPPDATA%\ModelPeek" >nul 2>&1
rmdir /s /q "%USERPROFILE%\AppData\LocalLow\ModelPeek" >nul 2>&1

echo [5/5] 准备彻底删除程序文件夹...
set "TARGET_DIR=%~dp0"
if "%TARGET_DIR:~-1%"=="\" set "TARGET_DIR=%TARGET_DIR:~0,-1%"

(
    echo @echo off
    echo timeout /t 1 /nobreak ^>nul
    echo taskkill /f /im prevhost.exe ^>nul 2^>^&1
    echo rd /s /q "%TARGET_DIR%"
    echo if exist "%TARGET_DIR%" ^(
    echo     timeout /t 1 /nobreak ^>nul
    echo     rd /s /q "%TARGET_DIR%"
    echo ^)
    echo msg * "ModelPeek 已成功彻底卸载，所有程序文件与自有注册表关联均已清理完毕！"
    echo del "%%~f0"
) > "%TEMP%\modelpeek_uninstall_cleanup_%RANDOM%.bat"

echo.
echo ========================================================
echo [SUCCESS] 卸载清理已交接执行，该文件夹即将被彻底删除！
echo ========================================================
for %%F in ("%TEMP%\modelpeek_uninstall_cleanup_*.bat") do set "CLEANUP_BAT=%%~fF"
if defined CLEANUP_BAT start "" /b "%CLEANUP_BAT%"
exit
