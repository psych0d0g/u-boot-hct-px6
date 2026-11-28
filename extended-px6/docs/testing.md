# How `extended-px6` was tested before and after flashing

Writing `uboot` cannot be undone by software if the new U-Boot does not start. So the image was tested in steps,
from no risk to flashing.

## 1. Static checks (no device)

* Vendor reproduction: tag `hct-px6-2023.05.30` builds byte-identical with the vendor `uboot.img`.
* `extended-px6` against the vendor binary (`extended-px6/tools/funcmatch.py`): all functions identical except `do_sd_first`
  (new), `do_sysboot` (`pxe_noprompt`), `putc` (only with `CONFIG_EXTENDED_PX6_RAMLOG`) and data offsets.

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
| no card | to be confirmed on the device |
| Mute held | to be confirmed on the device |

The RAM log build (`rk3399-extended-px6-ramlog_defconfig`) made the cold boot failure visible: the complete U-Boot log of
that boot was readable in the stock Android under `/sys/fs/pstore/console-ramoops-0`.
