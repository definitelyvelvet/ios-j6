@echo off
REM check-ios-root.bat - READ-ONLY. Verifies the iOS root on USERDATA (p26). Phone in TWRP.
cd /d "%~dp0"
set ADB=platform-tools\adb.exe
set RAWSHA=5ec5761d43b255dd5fecb40047b86db517199dd7d065365e623564bdbe80d16d
%ADB% wait-for-recovery
echo [1/3] last write log:
%ADB% shell "cat /tmp/dd.log 2>/dev/null || echo (no log)"
echo [2/3] HFS header on USERDATA (expect 48 58 = "HX" at the start of line 2):
%ADB% shell "dd if=/dev/block/mmcblk0p26 bs=512 skip=2 count=1 2>/dev/null | od -A d -t x1 | head -2"
echo [3/3] full 16 GiB hash with dd (about 5 minutes, please wait)
%ADB% shell "dd if=/dev/block/mmcblk0p26 bs=1048576 count=16384 2>/dev/null | sha256sum" > j6-port\root-readback.txt
type j6-port\root-readback.txt
findstr /i "%RAWSHA%" j6-port\root-readback.txt >nul && (echo. & echo  VERIFIED - iOS root is exact. Next: flash-ios-boot.bat) || (echo. & echo  NOT matching - send Claude a screenshot of this window.)
pause
