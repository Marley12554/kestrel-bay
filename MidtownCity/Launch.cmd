@echo off
setlocal
cd /d "%~dp0"
if not defined UE_ROOT if exist "%USERPROFILE%\Epic Games\UE_5.9\Engine\Binaries\Win64\UnrealEditor.exe" set "UE_ROOT=%USERPROFILE%\Epic Games\UE_5.9"
if not defined UE_ROOT set "UE_ROOT=C:\Program Files\Epic Games\UE_5.9"
if not exist "%UE_ROOT%\Engine\Binaries\Win64\UnrealEditor.exe" (
 echo Install Unreal Engine 5.9 or set UE_ROOT to your installation folder.
 pause
 exit /b 1
)
call "%UE_ROOT%\Engine\Build\BatchFiles\Build.bat" KestrelBayEditor Win64 Development -Project="%CD%\KestrelBay.uproject" -WaitMutex
if errorlevel 1 (
 pause
 exit /b 1
)
start "" "%UE_ROOT%\Engine\Binaries\Win64\UnrealEditor.exe" "%CD%\KestrelBay.uproject" -log
