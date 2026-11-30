# Booting from the SD card (`extended-px6` branch)

## Boot flow

```
bootcmd=sd_first;boot_android ${devtype} ${devnum};boot_fit;bootrkp;run distro_bootcmd;
```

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
