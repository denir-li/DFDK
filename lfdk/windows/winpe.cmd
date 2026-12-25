@echo off
rem Makes Windows PE media that start lfdk, with test signing enabled.
rem Needs the Windows ADK with its Windows PE add-on. To be run as administrator
rem in the "Deployment and Imaging Tools Environment" of the ADK.
setlocal

if "%~3"=="" goto usage
if /i not "%~1"=="/iso" if /i not "%~1"=="/ufd" goto usage

set "HERE=%~dp0"
set "WORK=%~2"
set "MOUNTED="

for %%f in (lfdk.exe lfdd.sys sign.ps1) do if not exist "%HERE%%%f" (
    echo %%f has to be in the directory of this script.
    exit /b 1
)

where copype >nul 2>&1
if errorlevel 1 (
    echo copype not found. Use the "Deployment and Imaging Tools Environment".
    exit /b 1
)

net session >nul 2>&1
if errorlevel 1 (
    echo This has to be run as administrator.
    exit /b 1
)

if exist "%WORK%" (
    echo %WORK% exists already. Give the name of a new directory.
    exit /b 1
)

echo === Signing the driver
powershell -NoProfile -ExecutionPolicy Bypass -File "%HERE%sign.ps1" "%HERE%lfdd.sys"
if errorlevel 1 goto failed

echo === Copying Windows PE
call copype amd64 "%WORK%"
if errorlevel 1 goto failed
if not exist "%WORK%\media\sources\boot.wim" goto failed

echo === Adding lfdk
dism /Mount-Image /ImageFile:"%WORK%\media\sources\boot.wim" /Index:1 /MountDir:"%WORK%\mount"
if errorlevel 1 goto failed
set "MOUNTED=1"

md "%WORK%\mount\lfdk"
copy /y "%HERE%lfdk.exe" "%WORK%\mount\lfdk" >nul
if errorlevel 1 goto failed
copy /y "%HERE%lfdd.sys" "%WORK%\mount\lfdk" >nul
if errorlevel 1 goto failed
if exist "%HERE%pci.ids" copy /y "%HERE%pci.ids" "%WORK%\mount\lfdk" >nul

>>"%WORK%\mount\Windows\System32\startnet.cmd" echo cd /d %%SystemDrive%%\lfdk
>>"%WORK%\mount\Windows\System32\startnet.cmd" echo lfdk.exe

dism /Unmount-Image /MountDir:"%WORK%\mount" /Commit
if errorlevel 1 goto failed
set "MOUNTED="

echo === Enabling test signing, for BIOS and UEFI
bcdedit /store "%WORK%\media\Boot\BCD" /set {default} testsigning on
if errorlevel 1 goto failed
bcdedit /store "%WORK%\media\EFI\Microsoft\Boot\BCD" /set {default} testsigning on
if errorlevel 1 goto failed

echo === Making the media
call MakeWinPEMedia %~1 "%WORK%" "%~3"
if errorlevel 1 goto failed

echo.
echo Done. Switch Secure Boot off on the computer to be tested.
exit /b 0

:failed
echo.
echo Failed.
if defined MOUNTED dism /Unmount-Image /MountDir:"%WORK%\mount" /Discard
exit /b 1

:usage
echo Usage: winpe.cmd /iso new-directory file.iso
echo        winpe.cmd /ufd new-directory E:
echo.
echo /ufd erases the USB drive. MakeWinPEMedia asks before it does.
exit /b 1
