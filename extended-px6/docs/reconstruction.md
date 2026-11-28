# How the vendor U-Boot was reconstructed

Target: `uboot.img` from the `uboot` partition of an AVIN Avant 4 (HCT PX6, Malaysk Android 11), identical to the
`uboot.img` in the Malaysk "PX6 A11" update package.

| Item | Value |
|---|---|
| Container | Rockchip `LOADER` image (not FIT), load address `0x200000`, two identical 2 MiB copies, sha256 in the header, no signature |
| Version string | `U-Boot 2017.09 (May 30 2023 - 16:11:19 +0800)` |
| Toolchain strings | `aarch64-linux-gnu-gcc (Linaro GCC 6.3-2017.05) 6.3.1 20170404`, `GNU ld (Linaro_Binutils-2017.05) 2.27.0.20161019` |
| Control DTB | `rockchip,rk3399-evb`, `stdout-path = serial@ff1a0000` (uart2, 1.5 Mbaud) |

The build date is only when HCT built it; the source is a year older.

## 1. Finding the base commit

1. `git log -S` on strings that appear in the binary narrowed the window on `rockchip-linux/u-boot` `next-dev`:
   `"%s:No hdmiphypll clk0 found"` exists since 2022-02-17 (`545a0218d6`), the old `"Bootdev%s: %s %s"` was replaced
   on 2022-04-24 (`5029b47418`).
2. Every commit in that window that touches a compiled file was built with Linaro 6.3.1 and compared function by
   function: each function of the build is searched in the vendor binary with address-dependent instruction fields
   masked (`b/bl`, `b.cond`, `cbz/tbz`, `adr/adrp`, `add/ldr/str` imm12, `ldr` literal) — `extended-px6/tools/funcmatch.py`.
3. Maximum at **`3f6560547e` (2022-04-15)**: 98.5 % of the code bytes. The next relevant commits (`c060f28d70` sdhci,
   `1848455f49` vop2) are not in the vendor binary.
4. With `CONFIG_OPTEE_ALWAYS_USE_SECURITY_PARTITION=y` the OP-TEE client functions match as well (99.1 %).

## 2. The HCT changes

Each remaining function was rewritten in C from the vendor disassembly (`extended-px6/tools/annot.py`,
`extended-px6/tools/fdiff.py`) until it compiled to the same instructions.

| File | Change |
|---|---|
| `drivers/core/*`, `include/dm/*` | Rockchip's API removed in 2020 is back (`of_alias_get_dev`, `dev_hide_prop`, `dev_present_prop`; revert of `6a1649e26d` without `of_get_stdout`) |
| `include/asm-generic/global_data.h` | two fields after `cur_serial_dev`: the "MCU UART" device and 8 unused bytes (`sizeof(gd)` 0x1c8 → 0x1d8) |
| `drivers/serial/serial-uclass.c` | console lookup compiled in despite `CONFIG_DEBUG_UART_ALWAYS`; Rockchip's older code back (hide/present pinctrl props, pre-loader serial by alias, bind the console in the live tree); new function that looks up alias `serial0` and stores it in `gd` as the MCU UART (`mcu serial no found`); unused accessors for that device; fixed baud rates in `serial_post_probe` for `serial@fdd50000/ff158000/ff030000` (RK3568/PX30 addresses, dead on RK3399) |
| `arch/arm/mach-rockchip/board.c`, `rk3399/rk3399.c` | `board_debug_init` calls the MCU UART lookup and an empty board hook |
| `arch/arm/mach-rockchip/boot_mode.c` | average of 100 SARADC readings |
| `arch/arm/mach-rockchip/boot_rkimg.c` | `setup_download_mode`: ADC 0/3 and GPIO 125/126 → env `board_sel`, `screen_sel`; factory test plug (ADC3 > 800, ADC0 31…61) → recovery; counter `mcu_rpt_recovery` > 1 → recovery (never written, dead) |
| `common/android_bootloader.c` | kernel command line gets `board.sel=`, `screen.sel=`, `b.mode=normal/recovery/panic`; BCB mode `bootloader` boots normally instead of fastboot |
| `drivers/video/drm/rockchip_display.c` | `screen_sel` (starts at −1) is set to 2 during probe; route `route-lvds` is skipped if bit 6 of `screen_sel` is set |
| `arch/arm/mach-rockchip/resource_img.c` | `list_del(&file->dtbs)` from `a8db0a45a4` removed (partial revert) |

What this means for the unit:

* U-Boot does **not** talk to the MCU. The "MCU UART" is only looked up (the control DTB has no `serial0` alias,
  so the lookup fails) and the accessors are never called.
* The "MCU recovery counter" is dead code; automatic recovery after a broken `boot` does not come from U-Boot.
* `board.sel=<adc0>,<gpio125>,<gpio126>,<adc3>` and `screen.sel` tell the vendor kernel which board and panel
  variant it runs on. One U-Boot image serves many HCT PX6 variants.

## 3. Layout details needed for byte identity

* GCC 6 places `.data`/`.bss` variables of one object in name order, and the U-Boot linker script sorts `.rodata*`
  by name (including `.rodata.<function>.str1.1` and `__func__.NNNN`). The original names of the HCT symbols are
  unknown; the chosen names sort to the same position (`hct_screen_sel`, `board_factory_test`, `serial_find_mcu`),
  and the number of declarations before `serial_post_probe` matches (that is why the unused MCU UART accessors exist).
* Built in-tree (relative `__FILE__`), without `.git` (no `-g<hash>` suffix), `SOURCE_DATE_EPOCH=1685434279` in
  time zone `Asia/Shanghai` (`SOURCE_DATE_TZ`, see the Makefile commit).

## 4. Result

`u-boot.bin` and the packed `uboot.img` (`loaderimage --pack --uboot u-boot.bin uboot.img 0x200000 --size 2048 2`)
are identical to the vendor files. `extended-px6/build.sh --vendor <vendor u-boot.bin>` repeats the check.
