# U-Boot for HCT PX6 (RK3399) car head units — reconstructed source

> [!CAUTION]
> **Flashing a bootloader can permanently brick your head unit.**
>
> * If a U-Boot written to the `uboot` partition does not start, **there is no software way back**. The unit stays
>   dark; recovery needs the case opened (maskrom via the USB OTG pads or an eMMC clock short, plus a PC with
>   `rkdeveloptool`). On most units these pads are not documented.
> * This has been tested on **one** unit (AVIN Avant 4, HCT board, Malaysk PX6 Android 11). Other PX6 units may use a
>   different loader, trust, partition layout or hardware. **Compare the sha256 of your own `uboot` partition with
>   the vendor hash below before doing anything.** If it differs, do not flash.
> * Make a backup of your `uboot` partition first and keep it off the device.
> * Do not flash while the unit can lose power (engine start, ignition off, low battery).
> * Never put a Rockchip IDB (anything at sector 64) on the SD card.
> * You do this **entirely at your own risk**. No warranty, no support obligation, see the GPL.

Source code of the U-Boot that ships on HCT-based **PX6 / RK3399** Android head units
(Android 10/11 generation, e.g. AVIN Avant 4, Malaysk "PX6 A11" firmware), reconstructed from the binary until the
build is **byte-identical**, plus a small extension that lets the unit **boot from the SD card first** and fall back
to the stock Android on eMMC.

The vendor never published this source. U-Boot is GPL-2.0+, so here it is.

**Discussion, test reports and `uboot` hashes of other units:**
[XDA thread](https://xdaforums.com/t/dev-bootloader-px6-rk3399-android-10-11-open-source-u-boot-for-hct-px6-head-units-mtch-mtce-reconstructed-vendor-source-sd-card-boot.4810483/).
Before anything else, post the sha256 of your `uboot` partition there
(`dd if=/dev/block/by-name/uboot bs=1M count=4 2>/dev/null | sha256sum`, root, read only).

| Branch / tag | Content |
|---|---|
| `hct-px6-2023.05.30` (tag) | Reconstructed vendor U-Boot. Builds **byte-identical** to the shipped `uboot.img` (`U-Boot 2017.09 (May 30 2023 - 16:11:19 +0800)`, sha256 `1638e334…89b4`). |
| `hct-px6` | Same as the tag. |
| `extended-px6` (default) | Vendor U-Boot + `sd_first` (SD before eMMC) + optional RAM console log. Running on a real unit. |

Base: [rockchip-linux/u-boot](https://github.com/rockchip-linux/u-boot) `next-dev` at `3f6560547e` (2022-04-15),
`rk3399_defconfig` + `CONFIG_OPTEE_ALWAYS_USE_SECURITY_PARTITION=y`, Linaro GCC 6.3.1 2017.05.
Everything HCT changed is in two commits on top; see [extended-px6/docs/reconstruction.md](../extended-px6/docs/reconstruction.md).

## What `extended-px6` adds

* **SD card first.** Before the normal Android boot, `sd_first` scans the SD card (`mmc 1`) with the U-Boot distro
  logic (`extlinux/extlinux.conf`, `boot.scr`, `efi/boot/bootaa64.efi`) on the partition marked *legacy BIOS bootable*.
  * no card, or nothing bootable on it → stock Android from eMMC, exactly as before
  * Mute key held (recovery key), `reboot recovery`, recovery command in `misc`, fastboot hotkey → SD is skipped,
    the stock recovery stays reachable
* **Optional RAM log** (`CONFIG_EXTENDED_PX6_RAMLOG`, `rk3399-extended-px6-ramlog_defconfig`): the U-Boot console is copied into
  the ramoops console zone. These units have no accessible debug UART; with this option the U-Boot log of a boot is
  visible in the next Android as `/sys/fs/pstore/console-ramoops-0`.

Everything else (DDR blob/miniloader in the IDB, trust/OP-TEE, display, HCT board detection) is unchanged.
SD card requirements and load addresses: [extended-px6/docs/sd-boot.md](../extended-px6/docs/sd-boot.md).

## Status

Tested on an AVIN Avant 4 (RK3399, HCT board, MCU MTCH, Malaysk PX6 Android 11):

* reconstructed tag: byte-identical with the vendor binary and the Malaysk package
* `extended-px6`: flashed to the `uboot` partition; cold boot (power removed) and warm reboot start Linux from the SD card,
  without a card the stock Android starts as before
* still to be confirmed on the device: boot without card after the last change, Mute → stock recovery

Other HCT PX6 units of the same generation very likely use the same `uboot.img` (the Malaysk package ships one image
for all PX6 units), but this is only verified on one device. Compare the sha256 of your `uboot` partition first.

## Risk

Writing the `uboot` partition is **not reversible by software if the new U-Boot does not start**. There is no
second copy the loader falls back to, and on most units the maskrom/USB path needs the case opened. Read
[extended-px6/docs/testing.md](../extended-px6/docs/testing.md) (how the image was tested before flashing, including a kexec
chain-load test that does not write anything) and keep a dump of your original `uboot` partition.
You flash this at your own risk.

## Build

```sh
# Linaro GCC 6.3.1 2017.05 (needed for byte-identical builds), e.g.
# git clone --depth 1 https://github.com/rockchip-android/gcc-linaro-6.3.1-2017.05-x86_64_aarch64-linux-gnu.git
export CROSS_COMPILE=/path/to/gcc-linaro-6.3.1-2017.05-x86_64_aarch64-linux-gnu/bin/aarch64-linux-gnu-

extended-px6/build.sh rk3399-extended-px6_defconfig          # -> out/uboot.img (SD first)
extended-px6/build.sh rk3399-extended-px6-ramlog_defconfig   # -> out/uboot.img (SD first + RAM log)

# vendor reproduction, on tag hct-px6-2023.05.30:
extended-px6/build.sh --vendor                         # must print BYTE-IDENTICAL if a vendor uboot.bin is given
```

Release images and their exact `SOURCE_DATE_EPOCH` are listed in the GitHub releases; rebuilding with that value
reproduces them bit for bit.

## License

GPL-2.0+, like U-Boot. The reconstructed HCT changes are a re-implementation from the binary. No vendor binaries
(DDR blob, miniloader, trust/OP-TEE, original images) are included in this repository.
