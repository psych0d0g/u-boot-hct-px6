# Booting from the SD card (`extended-px6` branch)

## Boot flow

```
bootcmd=sd_rescue;sd_first;emmc_android;boot_android ${devtype} ${devnum};boot_fit;bootrkp;run distro_bootcmd;recovery_last;
```

1. `sd_rescue`: rescue card (every boot mode, see below).
2. `sd_first`: SD card (normal boot only).
3. `emmc_android`: Android `boot`/`vendor_boot` from eMMC (every mode except recovery).
4. `boot_android`: the stock Android path (stock firmware, recovery). Refuses a normal start of an eMMC with `vendor_boot`.
5. `boot_fit`, `bootrkp`, `distro_bootcmd`: unchanged stock fallbacks.
6. `recovery_last`: nothing started → reboot into the eMMC recovery.

`sd_first` runs `sd_boot` only if `rockchip_get_boot_mode()` reports **NORMAL** or **UNDEFINE**. UNDEFINE is what a
cold boot after power removal reports (no reboot reason in the PMU-GRF); HCT's own code treats it as normal too.
Every other mode (recovery key = Mute, `reboot recovery`, recovery command in `misc`, fastboot hotkey) skips the SD.

`sd_boot`:

1. `mmc dev 1` (SD, `dwmmc@fe320000`). No card → `sd_first: no SD card`, continue with the eMMC.
2. `sd_logo`: shows `/logo.bmp` from the bootable SD partition, if there is one.
3. `pxe_noprompt=1`, `ramdisk_addr_r=0x0c000000`, `initrd_high`/`fdt_high` = no relocation.
4. `sd_android` (see below). Returns only if it cannot boot; variables and boot device are restored.
5. Distro scan of `mmc 1`: the partition with the GPT attribute *legacy BIOS bootable*, otherwise partition 1.
   Files tried: `/extlinux/extlinux.conf`, `/boot/extlinux/extlinux.conf`, `boot.scr.uimg`, `boot.scr`,
   `efi/boot/bootaa64.efi`.
6. If nothing boots: `sd_first: no boot from SD, back to eMMC`, variables restored, `mmc dev 0`, normal Android boot.

## Android from the SD card (`sd_android`)

Used when the card has GPT partitions named `boot` and `vendor_boot`.

* Boot image header v3/v4 in `boot`, vendor boot header in `vendor_boot`; kernel, vendor ramdisk, ramdisk and
  bootconfig are loaded like on Android. No AVB, no OP-TEE calls, no attestation keys (same as the extlinux path).
* **The DTB comes from the dtb section of `vendor_boot`** (no resource image, no dtbo). Without it: no Android start.
* The command line is the one from the boot images plus HCT's `board.sel`/`screen.sel`/`b.mode`; U-Boot's
  `androidboot.*` values go into the bootconfig. Keys already set by `vendor_boot` are not added twice (the kernel
  drops the whole bootconfig on a duplicate key). `androidboot.storagemedia` is not set.
* The BCB is read from `misc` **of the card** (offset 0). If it asks for anything but a normal boot (e.g.
  `boot-recovery` left by `reboot recovery`), `sd_android` does not boot and the extlinux path follows. Clear it
  (first 2048 bytes of the card's `misc`) once it is handled.
* Kernel: raw `Image`, or LZ4 **frame format** (`lz4 -9 Image Image.lz4`; not the legacy format of the kernel's
  `Image.lz4` target, `lz4 -l`), loaded to `0x06000000` and unpacked to `0x00400000` (64 MiB max).

| What | Address |
|---|---|
| Kernel | `0x00400000` (2 MiB aligned, mainline `Image` has `text_offset` 0) |
| LZ4 kernel (compressed) | `0x06000000`, up to `0x08300000` |
| DTB | `0x0bf00000` |
| vendor ramdisk + ramdisk + bootconfig | `0x0c000000` |

## Rescue card (`sd_rescue`)

First command of `bootcmd`, in **every** boot mode (normal, recovery from key/register/`misc`, watchdog, panic).
loader, fastboot and Rockusb are handled before `bootcmd` and stay reachable.

* Marker: a GPT partition named `rescue` on the SD card. It must start with an Android boot image, header v0–v2
  (e.g. TWRP). Anything else is logged and ignored.
* The image is booted like `sd_android` (no AVB, OP-TEE or attestation). The DTB comes from the image itself: the
  `dtb` section (header v2), otherwise a plain DTB in the `second` section. A BCB on the card is not evaluated.
* With the card inserted every boot ends in the rescue recovery; pull the card to leave it.

## Android from eMMC (`emmc_android`)

Same as `sd_android`, from the boot device (eMMC): GPT partitions `boot` (header v3/v4) and `vendor_boot`, DTB from
`vendor_boot`, LZ4 kernel, BCB from `misc` of the eMMC at offset 0. Runs in every boot mode except recovery (also after
`reboot,watchdog` or a panic, so the installed ROM starts and not a fallback). Without `boot` and `vendor_boot` it
returns at once. If it fails, `boot_android` does not try the same images (it would take the DTB from `resource`,
check AVB and unpack an LZ4 kernel over itself); the chain continues and ends in `recovery_last`.

## `androidboot.boot_devices`

`sd_android`/`sd_rescue` and `emmc_android` set `androidboot.boot_devices` in the bootconfig (`fe320000.mmc` for the
card, `fe330000.mmc` for the eMMC), so `/dev/block/by-name` points at the device the ROM was started from. A
`androidboot.boot_devices` line in the `vendor_boot` bootconfig is commented out (`#`, same size).

## Recovery as last resort (`recovery_last`)

Last command of `bootcmd`. If it is reached outside recovery mode and the eMMC `recovery` partition starts with an
Android boot image, U-Boot writes the `reboot recovery` value (`0x5242c303`) into the PMU-GRF and resets; the second
pass starts the recovery with its own DTB. In recovery mode it does nothing, so there is no loop.

## Recovery commands

* BCB position: offset 0 of `misc`, or 16 KiB only if the boot image is known to be older than Android 10. A broken
  or unreadable header no longer selects 16 KiB.
* A BCB `boot-recovery` in the card's `misc` **with arguments** (a line starting with `--`, e.g. an interrupted
  `--update_package` or `--wipe_data`) reboots into the eMMC recovery (if it holds an Android boot image) instead of
  falling back to extlinux. Without arguments (plain `reboot recovery` of a ROM on the card) the extlinux path follows
  as before.
* When the recovery mode comes from a BCB in `misc`, a `reboot recovery` value in the boot mode register is cleared as
  well. The stock U-Boot kept it, and the next reboot without a reason (e.g. `adb reboot`) went into recovery again.

## Boot logo from the SD card

`sd_logo` looks for `/logo.bmp` on the first partition with the GPT attribute *legacy BIOS bootable* and shows it
(BMP like the stock `logo.bmp`, 8/24/32 bpp). Without it the logo from the eMMC resource stays. On the tested unit
the panel shows nothing during U-Boot, not even with the stock U-Boot, so this is not verified.

## Recovery key

The recovery key is the ADC key on SARADC channel 1 (Mute on the tested unit; channel 2 is configured too).
`extended-px6` changes the stock behaviour:

* key held → always recovery. The stock U-Boot started the Rockusb download mode instead whenever VBUS was present
  on the OTG port (black screen, waits for a PC). Rockusb stays reachable with `reboot loader`.
* the kernel DTB is chosen in `board_init()`, before the key is read, from `boot` unless the boot mode is already
  recovery. So with the key U-Boot writes the `reboot recovery` value (`0x5242c303`) into the PMU-GRF boot mode
  register and resets; the second pass loads the DTB from `recovery`. No loop: in the second pass the mode is
  already recovery.
* every boot logs the six SARADC channels (`extended-px6: saradc …`) to help find other keys wired to the SoC.

## U-Boot log for Linux

With `CONFIG_EXTENDED_PX6_RAMLOG` (ramlog defconfig) every console character is copied into the ramoops console
zone at `0x140000`, and `CONFIG_EXTENDED_PX6_DT_LOG` (default with RAMLOG) adds the last 32 KiB of it to the kernel
DT as `/chosen/extended-px6,u-boot-log`:

```
cat /proc/device-tree/chosen/extended-px6,u-boot-log
```

## Card requirements

* Boot partition: FAT32 (ext2/ext4 without newer features also works), GPT attribute bit 2 set
  (`sgdisk -A <n>:set:2`).
* **Keep LBA 64 empty.** A Rockchip IDB on the card can make the stock recovery run an `sdfwupdate`.
* `extlinux/extlinux.conf`, for example:

  ```
  default linux
  timeout 1

  label linux
  	kernel /Image
  	fdt /your-board.dtb
  	initrd /initrd
  	append console=ttyS2,1500000 ...
  ```

  * **No `menu` lines.** In U-Boot 2017.09 any `menu` line (even `menu title`) makes `sysboot` interactive. These
    units have an open debug UART that delivers noise, so the menu never times out. `extended-px6` sets `pxe_noprompt`
    during the SD scan to prevent this, but the config should not rely on it.
  * **`fdt` is mandatory.** Without it the kernel gets the vendor kernel DTB that U-Boot loaded from `boot`.

## Load addresses (fixed)

| What | Address | Limit |
|---|---|---|
| Kernel `Image` | `0x00280000`, moved by `booti` to `0x00400000` | about 120 MiB (must end below the DTB) |
| DTB | `0x08300000`, not relocated | < 1 MiB (OP-TEE starts at `0x08400000`) |
| initrd | `0x0c000000`, not relocated | — |

OP-TEE occupies `0x08400000–0x0a1fffff`; U-Boot removes it from `/memory`.

## What U-Boot changes in the kernel command line and DT

* The `append` line is used as is. If the U-Boot console is disabled (no pre-loader serial), Rockchip's
  board code removes `earlycon=` from the command line. On a normal cold boot the console is enabled and
  `earlycon=` stays.
* Rockchip's usual DT fixups (memory banks without ATF/OP-TEE, logo memory) are applied.
* `board.sel`, `screen.sel`, `b.mode`, `androidboot.*` are only added on the Android paths (`boot_android`,
  `sd_android`), not for `sysboot`.
