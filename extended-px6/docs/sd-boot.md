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
2. `pxe_noprompt=1`, `ramdisk_addr_r=0x0c000000`, `initrd_high`/`fdt_high` = no relocation.
3. Distro scan of `mmc 1`: the partition with the GPT attribute *legacy BIOS bootable*, otherwise partition 1.
   Files tried: `/extlinux/extlinux.conf`, `/boot/extlinux/extlinux.conf`, `boot.scr.uimg`, `boot.scr`,
   `efi/boot/bootaa64.efi`.
4. If nothing boots: `sd_first: no boot from SD, back to eMMC`, variables restored, `mmc dev 0`, normal Android boot.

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
* `board.sel`, `screen.sel`, `b.mode`, `androidboot.*` are only added on the Android path (`boot_android`), not for
  `sysboot`.
