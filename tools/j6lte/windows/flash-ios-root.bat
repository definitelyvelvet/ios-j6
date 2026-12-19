@echo off
REM flash-ios-root.bat - ERASES USERDATA (mmcblk0p26) and writes the iOS 16.7.16
REM (iPhone X) HFS+ root built in your PRIVATE repo definitelyvelvet/ios-j6-root.
REM Only USERDATA is written. BOOT, RECOVERY (TWRP), EFS, SYSTEM are not touched.
REM Phone: booted into TWRP, plugged in.
setlocal enabledelayedexpansion
cd /d "%~dp0"
set ADB=platform-tools\adb.exe
set GZSHA=a8f3a85f368b1c422d98eba6feae2c987f4785c02688386a346d2a63c19bfcc4
set RAWSHA=5ec5761d43b255dd5fecb40047b86db517199dd7d065365e623564bdbe80d16d
set RAWSIZE=17179869184

echo [1/7] checking the 3 downloaded parts in j6-port\
call :size j6-port\ios-j6-root.img.gz.part00 1992294400 || goto :fail
call :size j6-port\ios-j6-root.img.gz.part01 1992294400 || goto :fail
call :size j6-port\ios-j6-root.img.gz.part02 1926264537 || goto :fail

echo [2/7] joining parts and checking SHA-256 (takes a minute)
if not exist j6-port\root.img.gz copy /b j6-port\ios-j6-root.img.gz.part00+j6-port\ios-j6-root.img.gz.part01+j6-port\ios-j6-root.img.gz.part02 j6-port\root.img.gz >nul
certutil -hashfile j6-port\root.img.gz SHA256 | findstr /i "%GZSHA%" >nul || (echo STOP: root.img.gz hash wrong - delete j6-port\root.img.gz and re-download the parts. & goto :fail)
echo       hash OK

echo [3/7] waiting for TWRP
%ADB% wait-for-recovery
%ADB% shell "ls -l /dev/block/platform/*/by-name/USERDATA" | findstr /c:"mmcblk0p26" >nul || (echo STOP: USERDATA is not mmcblk0p26 on this phone. & goto :fail)
for /f %%S in ('%ADB% shell "blockdev --getsize64 /dev/block/mmcblk0p26"') do set PSIZE=%%S
echo       USERDATA size: !PSIZE! bytes
powershell -NoProfile -Command "if ([int64]'!PSIZE!' -lt [int64]'%RAWSIZE%') { exit 1 }" || (echo STOP: USERDATA smaller than the iOS image. & goto :fail)

echo [4/7] checking TWRP has gzip
%ADB% shell "echo gzip-works | gzip -c | gzip -dc" | findstr /c:"gzip-works" >nul || (echo STOP: TWRP has no working gzip. Tell Claude. & goto :fail)

echo.
echo  !!! This ERASES ALL ANDROID DATA on the J6 (USERDATA p26) and writes iOS. !!!
set /p OKAY=Type WIPE and press Enter to continue: 
if /i not "!OKAY!"=="WIPE" (echo Cancelled, nothing written. & goto :end)

echo [5/7] unmounting /data in TWRP
%ADB% shell "umount /sdcard 2>/dev/null; umount /data 2>/dev/null; umount /data 2>/dev/null; grep -c mmcblk0p26 /proc/mounts" > j6-port\mounts.txt
findstr /x "0" j6-port\mounts.txt >nul || (echo STOP: /data is still mounted. In TWRP: Mount - untick Data, then run again. & goto :fail)

echo [6/7] writing iOS to USERDATA (16 GiB, about 10-20 minutes, do not unplug)
%ADB% exec-in "gzip -dc | dd of=/dev/block/mmcblk0p26 bs=1048576 2>/tmp/dd.log; sync" < j6-port\root.img.gz
%ADB% shell "cat /tmp/dd.log"

echo [7/7] verifying what is on the phone (about 5 minutes)
%ADB% shell "dd if=/dev/block/mmcblk0p26 bs=1048576 count=16384 2>/dev/null | sha256sum" > j6-port\root-readback.txt
type j6-port\root-readback.txt
findstr /i "%RAWSHA%" j6-port\root-readback.txt >nul || (echo VERIFY FAILED - the write is not exact. Tell Claude, do not boot iOS. & goto :fail)
echo.
echo  iOS root written and VERIFIED. Next: run flash-ios-boot.bat
goto :end

:size
if not exist %1 (echo STOP: missing %1 - download it from the private release. & exit /b 1)
if not "%~z1"=="%2" (echo STOP: %1 is %~z1 bytes, expected %2 - re-download it. & exit /b 1)
echo       %~nx1 OK
exit /b 0

:fail
echo.
echo Stopped. Nothing after the failed step was done.
:end
pause
