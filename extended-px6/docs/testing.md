# How `extended-px6` was tested before and after flashing

Writing `uboot` cannot be undone by software if the new U-Boot does not start. So the image was tested in steps,
from no risk to flashing.

## 1. Static checks (no device)

* Vendor reproduction: tag `hct-px6-2023.05.30` builds byte-identical with the vendor `uboot.img`.
* `extended-px6` against the vendor binary (`extended-px6/tools/funcmatch.py`): all functions identical except `do_sd_first`
  (new), `do_sysboot` (`pxe_noprompt`), `putc` (only with `CONFIG_EXTENDED_PX6_RAMLOG`) and data offsets. Later additions
  (`sd_android`, logo, DT log, recovery key) change the Android boot path, the display logo loader and
  `setup_download_mode`; everything else stays identical.

## 2. Chain-load from the running Android via kexec (nothing written)

The vendor Android kernel (4.19) has no kexec, a module provides it. U-Boot is linked to `0x200000` and is not
position independent, so it is wrapped (`extended-px6/kexec/uboot-wrap.S`):

* arm64 Image header (flags `0xa`, image size 16 MiB), then `u-boot.bin`, then a trampoline at the end
* the trampoline writes markers into the ramoops zone, disables the arch timers, masks and clears all GIC
  SPIs/PPIs/SGIs (distributor and the six redistributors), copies the payload to `0x200000`, invalidates the
  I-cache and jumps

The kexec test build (`extended-px6/kexec/kexec-test.patch`) additionally logs every init call into the ramoops zone,
skips the logo (the display is still running from Android), keeps U-Boot below `0xf7000000` (the GIC LPI pending
tables of the previous kernel stay active there) and resets instead of booting Android after `sd_first`.
A hardware watchdog (21 s) was armed before every jump.

| Run | Result |
|---|---|
| 02 | U-Boot dies before its first character |
| 03 | runs through relocation, hangs in `initr_enable_interrupts` (timer/GIC state of the previous kernel) |
| 04 | after the trampoline cleanup: up to `board_late_init`, hangs in the display init (display still running) |
| 05 | logo skipped: `sd_first` reads the SD card, finds nothing bootable, falls back to eMMC |
| 06/07 | card with boot partition: `extlinux.conf` found, `sysboot` waits forever in its menu (open UART noise) |
| 08 | menu fixed: Linux from the SD card starts |

Only the hangs in 03/04 are kexec artefacts; on a cold boot timers, GIC and display are clean.

## 3. After flashing

| Case | Result |
|---|---|
| warm reboot from Android, boot card inserted | Linux from SD |
| cold boot (power removed), first image | stock Android: `boot mode: None` → `sd_first: boot mode 10, SD skipped`. Fixed: UNDEFINE is now accepted |
| cold boot (power removed), fixed image | Linux from SD; the GIC reports freshly allocated LPI tables, so no previous kernel was involved |
| no card | stock Android from eMMC |
| `reboot,watchdog` from Linux on SD | `sd_first: boot mode 8, SD skipped` → stock Android (remote way back to the stock system) |
| card with `boot`/`vendor_boot` (Android 15 based ROM, mainline kernel) | Android from SD, DTB from `vendor_boot` |
| BCB `boot-recovery` left in the card's `misc` | `sd_android` declines, extlinux on the same card boots |
| `reboot recovery` | recovery from eMMC |
| Mute held, stock U-Boot logic | black screen: with VBUS Rockusb; without it the recovery kernel got the DTB of `boot` |
| Mute held, fixed (`extended-px6-2026.11.30`) | one extra reset, then recovery from eMMC with its own DTB |

| rescue card (kexec test, then flashed 2026-12-01), cold boot | TWRP from the card, DTB from its `dtb` section |
| rescue card, `boot-recovery` pending in eMMC `misc` | `boot mode: recovery (misc)` → TWRP from the card |
| Android from SD with an LZ4 kernel | kernel unpacked, `/proc/bootconfig` has `androidboot.boot_devices=fe320000.mmc` once |
| `emmc_android` on stock eMMC (kexec test) | returns (no `vendor_boot`), the chain ends in `recovery_last` → eMMC recovery |
| Android from eMMC, recovery arguments in the card's BCB, boot mode register after `recovery (misc)` | not verified yet |

The rescue card, `emmc_android`, `recovery_last` and the BCB changes were reviewed before flashing; the review found a
possible reset loop (fixed: `boot_android` refuses eMMC images with `vendor_boot`, `emmc_android`/`recovery_last` also
run after watchdog/panic) and a memory reservation leak after a failed attempt (fixed).

`sd_android`, the DT log and the recovery key change were tested the same way: first by kexec chain-load
(nothing written; Android from SD and the U-Boot log under `/proc/device-tree/chosen`), then flashed.

The RAM log build (`rk3399-extended-px6-ramlog_defconfig`) made the cold boot failure visible: the complete U-Boot log of
that boot was readable in the stock Android under `/sys/fs/pstore/console-ramoops-0`.
