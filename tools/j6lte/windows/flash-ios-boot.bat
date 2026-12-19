@echo off
REM flash-ios-boot.bat - WRITES j6-port\ios-boot.img (iOS boot: XNU + eMMC root on USERDATA) to BOOT (mmcblk0p10) ONLY.
REM Verifies the upload and the readback against j6-port\ios-boot.sha256 first.
REM Undo any time: restore-stock-boot.bat
cd /d "%~dp0"
set ADB=platform-tools\adb.exe
if not exist j6-backup\BOOT.img (echo STOP: no BOOT backup! & pause & exit /b 1)
for /f "tokens=1,2" %%A in (j6-port\ios-boot.sha256) do (set SHA=%%A& set SIZE=%%B)
echo Test image: %SIZE% bytes, sha256 %SHA%
%ADB% wait-for-recovery
%ADB% push j6-port\ios-boot.img /tmp/ios-boot.img
%ADB% shell "sha256sum /tmp/ios-boot.img" > j6-port\pushed.txt
findstr /c:"%SHA%" j6-port\pushed.txt >nul || (echo STOP: upload corrupted, not flashing. & pause & exit /b 1)
%ADB% shell "dd if=/tmp/ios-boot.img of=/dev/block/mmcblk0p10 bs=1048576 2>&1; sync" > j6-port\dd-output.txt
%ADB% shell "head -c %SIZE% /dev/block/mmcblk0p10 | sha256sum" > j6-port\readback.txt
findstr /c:"%SHA%" j6-port\readback.txt >nul || (echo READBACK MISMATCH - run restore-stock-boot.bat! & type j6-port\readback.txt & pause & exit /b 1)
%ADB% shell "rm -f /tmp/ios-boot.img"
echo BOOT written and verified. Rebooting into the test...
echo WATCH THE SCREEN: XNU text, then iOS starting (launchd and services). First boot is SLOW.
%ADB% reboot
echo If it hangs: VOL DOWN+POWER, then VOL UP+POWER into TWRP, then run 4-read-probe-result.bat
pause
