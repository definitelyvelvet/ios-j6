# iOS 16 on the Samsung Galaxy J6 (SM-J600F, `j6lte`, Exynos 7870)

Port by Velvet (`definitelyvelvet`) with Claude, based on the A5 2016 port
(`orhunnx/ios-a5xelte`, Exynos 7580) and its donor `dipa-studio/ios-sweet`.
Device dumps, partition backups, serials and Apple files stay out of git.

Observations from the phone, build results and guesses are kept apart below.

## Hardware facts (from the J6's own device tree / dmesg, 2026-12-18)

| Block | J6 (Exynos 7870) | A5 2016 (Exynos 7580) |
|---|---|---|
| CPU | 8x Cortex-A53 r0p4 (MIDR 0x410fd034), PSCI | 8x Cortex-A53 |
| MMFR0 | 0x1122 (no 16 KiB granule -> 4 KiB XNU) | 0x1122 |
| GIC | GIC-400 (GICv2), dist 0x104e1000, cpu 0x104e2000 | GICv2 at 0x10c01000/0x10c02000 |
| Timer | arch timer, 26 MHz, PPIs 13/14/11/10; CNTFRQ_EL0 reads 0 | same quirk |
| RAM | 0x40000000+0x3d800000, 0x80000000+0x80000000 (3 GB) | 2 GB |
| XNU RAM window | 0xb8000000..0xefe00000 (894 MiB, no reservation inside) | 0x80000000.. |
| DECON / DSIM | 0x14830000 / 0x14800000, video mode, no SYSMMU | same addresses, command mode |
| Framebuffer | 0x67000000, 720x1480 XRGB8888 (S6E8AA5X01 panel) | 0x67000000, 1080x1920 |
| eMMC | dwmmc0 0x13540000 | 0x13540000 |
| GPU | Mali-T830 MP1 at 0x11400000 | Mali-T720 at 0x11400000 |
| Watchdog | exynos7-wdt 0x10170000 (0x101b0000 is the MCT here!) | 0x101b0000 |
| PMU (reboot) | 0x10480000: INFORM2 0x808, INFORM3 0x80c, SWRESET 0x400 | 0x10460000 |
| Touch | Zinitix BT532 (I2C) | Zinitix ZT7538 |
| PMIC | S2MPU05 | S2MPU03 |
| Keys | gpio-keys: power, vol up, vol down (no home key) | + home key |
| Log page | log_kernel 0x46800000 (2 MiB); markers at 0x46801000 | 0x469ff000 |

Partitions (mmcblk0): EFS p3, CPEFS p4, PARAM p9, BOOT p10 (32 MiB),
RECOVERY p11 (TWRP 3.7.0), DTBO p12, SYSTEM p18, VENDOR p19, USERDATA p26 (~24 GiB).
BOOT is a v0 Android image with a Samsung DTBH (chip 7870, rev 2-255 entry used).

Do not use the last page of log_kernel for markers: its final 8 bytes are
Samsung's "sec_log buffer full" magic; zeroing them makes TWRP's
`/proc/last_kmsg` copy only the start of the buffer.

## Device results

- **2026-12-18 probe v3** (`shim/j6lte/probe/j6probe.S`, BOOT p10 only, readback
  verified): TWRP last_kmsg held `J6XNU001`, CurrentEL 0x4, SCTLR_EL1 0x30c5183c
  (MMU off), FDT 0x48000000 (valid magic), Image 0x40080000, MMFR0 0x1122,
  PFR0 0x2222, CNTFRQ 0, result 3; PMU soft reset into recovery worked.
- **2026-12-18 display probe v4** (`probe/j6disp.c`): plain RAM writes to
  0x67000000 appear on the panel (user saw red/green/blue stripes and the white
  bar). No display register writes needed.
- **2026-12-18 console v5** (`console/j6con-probe.c`): text console on screen.
  User read: DECON VIDCON0 0x7, VIDOUTCON0 0x01000000 (LCD on, RGB/video IF),
  TRIGCON 0x40, WINCON0 0x0001e001, BUF0 0x67000000, DSIM status 0x01138002,
  DSIM config 0x3f, SYSMMU ctrl 0; CNTPCT advances.

## Built, not yet tested on the phone

- `shim/j6lte/` XNU loader (SWEETXNU v1 payload as the BOOT ramdisk, same
  contract as the a5xelte loader), with an on-screen progress console.
  First test uses `shim/j6lte/fakekernel/` instead of XNU.

## Kernel build

- 2026-12-18 CI run 50379471272 (`.github/workflows/xnu-j6.yml`, macos-15-intel):
  success. 147 Samsung/J6 patches applied (0082..0228 via a5xelte-apply-patches.py),
  A53 firehose, no LSE instructions in `kernel.development.a5xelte` (unstripped
  SHA-256 78e4996d...). Entry marker at 0x46801100 confirmed in the binary.
- BOOT image from `tools/j6lte/make-xnu-boot.sh`: entry PA 0xb9419488, kernel
  end PA 0xba880000, boot-args `debug=0xc serial=3 cpus=1 keepsyms=1
  -enable_kprintf_spam -noprogress a5touch=0 a5keys=0 wdt=-1`. Not yet booted.

## First XNU boot (2026-12-19, LZ4 BOOT image, photo from Velvet)

- S-Boot rejected the raw 20.3 MB ramdisk ("invalid ramdisk length"); the
  LZ4-packed 8.5 MB payload was accepted.
- XNU ran on the J6 and printed its boot log on the 720x1480 panel through
  pthread/AMFI/vnguard/PRNG init, read the J6 ADT (iBoot version j6lte-entry),
  then panicked: `Unable to find driver for this platform: "D211AP"
  @IOPlatformExpert.cpp:2319`. Cause: the J6 root compatible lacked
  `samsung,a5xelte`, the IONameMatch of SweetPlatformExpert. Fixed in
  mkadt_j6lte.py (no kernel rebuild needed).
- Known follow-up: SweetFramebuffer/AppleCLCD hardcode 1080x1920; the J6 ADT
  publishes `samsung,j6lte-display` so it does not match yet.

- **2026-12-19 second XNU boot** (ADT with `samsung,a5xelte`, sha256 89254dca...):
  IOKit and BSD came up. Photo shows Skywalk self-tests PASSED,
  `bsd_autoconf: calling kminit`, lo0/gif0/stf0 attached, `A5XELTE KEYS:
  disabled`, `A5XELTE TOUCH: enabled=0`, then the kernel waits for the root
  device: `Waiting on <dict>IOProviderClass=IOMedia, Content=Apple_HFS`.
  No eMMC node was published, so this is the expected stop.

## iOS root (2026-12-19)

- Userland: iPhone X (iPhone10,3 / D22AP) iOS 16.7.16 20H392, chosen over the
  iPhone 8 Plus because the J6 has no Home button (gesture UI) and is 18.5:9.
- Built from Apple's IPSW by the PRIVATE repo definitelyvelvet/ios-j6-root
  (Linux runner, mkiosroot.sh + sweet-root-tweaks.py); 16 GiB HFS+ image,
  raw sha256 5ec5761d..., stored only as a private release. Never publish it.
- Read-only eMMC test on the phone: `BSD root: emmcroot0`, HFS rejects the
  Android filesystem in USERDATA (`unknown Volume Signature`, error 22), retries.
- J6 ADT now: iPhone10,3/D22AP, home-button-type 2, real D22AP /product
  (research/ipsw-x/d22ap.adt, ignored by git), /a5xelte-emmc.
- Windows scripts: tools/j6lte/windows/flash-ios-root.bat (USERDATA p26 only,
  full readback hash) and flash-ios-boot.bat.

## Side project

- `shim/j6lte/video/`: bare-metal MJPEG player (4 KiB MMU + caches, stb_image),
  plays a J6VIDEO1 container from the BOOT ramdisk 2x scaled, then reboots
  into Download mode (INFORM3 0x12345671). Host-tested decode of all frames.

## Next

1. Loader + fake kernel handoff on the phone.
2. J6 ADT generator (GICv2 0x104e1000, 26 MHz timer, RAM window, 720x1480 fb).
3. `MACHINE_CONFIG=J6LTE` (or reuse A5XELTE with J6 ADT values) built in CI.
