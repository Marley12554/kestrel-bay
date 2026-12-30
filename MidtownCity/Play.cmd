@echo off
setlocal
cd /d "%~dp0"
if not defined UE_ROOT if exist "%USERPROFILE%\Epic Games\UE_5.9\Engine\Binaries\Win64\UnrealEditor.exe" set "UE_ROOT=%USERPROFILE%\Epic Games\UE_5.9"
if not defined UE_ROOT set "UE_ROOT=C:\Program Files\Epic Games\UE_5.9"
if not exist "%UE_ROOT%\Engine\Binaries\Win64\UnrealEditor.exe" (
 echo Set UE_ROOT to your Unreal Engine 5.9 installation.
 pause
 exit /b 1
)
if not exist "Binaries\Win64\UnrealEditor-KestrelBay.dll" (
 call "%UE_ROOT%\Engine\Build\BatchFiles\Build.bat" KestrelBayEditor Win64 Development -Project="%CD%\KestrelBay.uproject" -WaitMutex -MaxParallelActions=2
 if errorlevel 1 (
  pause
  exit /b 1
 )
)
start "" "%UE_ROOT%\Engine\Binaries\Win64\UnrealEditor.exe" "%CD%\KestrelBay.uproject" -game -windowed -ResX=1280 -ResY=720 -NoLiveCoding
