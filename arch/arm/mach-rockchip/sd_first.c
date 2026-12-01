// SPDX-License-Identifier: GPL-2.0+
/*
 * extended-px6: try the SD card before booting from eMMC (normal boot mode only).
 */
#include <common.h>
#include <command.h>
extern int rockchip_show_bmp(const char *bmp);
#include <boot_rkimg.h>
#include <fs.h>
#include <part.h>
#include <blk.h>
#include <android_bootloader.h>
#include <blk.h>
#include <malloc.h>
#include <part.h>
#include <sysmem.h>
#include <android_image.h>
#include <android_image.h>
#include <asm/io.h>
#include <asm/arch/boot_mode.h>

#define SD_ANDROID_KERNEL	0x00400000UL	/* 2 MiB aligned: mainline arm64 Image has text_offset 0 */
#define SD_ANDROID_FDT		0x0bf00000UL
#define SD_ANDROID_RAMDISK	0x0c000000UL
#define SD_ANDROID_KERNEL_C	0x06000000UL	/* lz4 kernel (frame format), up to 0x08300000 */

/* eMMC boot device while the SD card is tried; android_bootloader.c switches back to it before bootm */
struct blk_desc *sd_android_emmc;

static int do_sd_first(cmd_tbl_t *cmdtp, int flag, int argc, char * const argv[])
{
	int mode = rockchip_get_boot_mode();

	/* After power-on the PMU-GRF holds no reboot reason: treat UNDEFINE like NORMAL (as HCT's b.mode does) */
	if (mode != BOOT_MODE_NORMAL && mode != BOOT_MODE_UNDEFINE) {
		printf("sd_first: boot mode %d, SD skipped\n", mode);
		return CMD_RET_SUCCESS;
	}

	if (env_get("sd_boot"))
		run_command("run sd_boot", 0);

	return CMD_RET_SUCCESS;
}

static const char * const sd_android_vars[] = {
	"bootargs", "kernel_addr_r", "fdt_addr_r", "ramdisk_addr_r", "bootm-no-reloc", "android_addr_r",
	"os_comp", "andr_bootargs", "android_root_devnum", "android_slotsufix", "kernel_addr_c", "xbc_boot_devices",
};

/* Android (boot + vendor_boot) from device sd; "what" names it in the log. Returns on failure. */
static int own_android(struct blk_desc *sd, const char *what)
{
	char *save[ARRAY_SIZE(sd_android_vars)];
	disk_partition_t part;
	ulong addr;
	int i, ret;

	if (!sd || (!env_get("sd_rescue") && (part_get_info_by_name(sd, "boot", &part) < 0 ||
	    part_get_info_by_name(sd, "vendor_boot", &part) < 0))) {
		printf("sd_first: no boot/vendor_boot on %s, no Android start\n", what);
		return CMD_RET_SUCCESS;
	}

	for (i = 0; i < ARRAY_SIZE(sd_android_vars); i++) {
		char *v = env_get(sd_android_vars[i]);

		save[i] = v ? strdup(v) : NULL;
	}
	sd_android_emmc = rockchip_get_bootdev();
	env_set("sd_android", "1");
	env_set_hex("kernel_addr_r", SD_ANDROID_KERNEL);
	env_set_hex("fdt_addr_r", SD_ANDROID_FDT);
	env_set_hex("ramdisk_addr_r", SD_ANDROID_RAMDISK);
	/* lz4 frame kernel: loaded here, unpacked to kernel_addr_r (up to CONFIG_SYS_BOOTM_LEN = 64 MiB, ends 0x04400000) */
	env_set_hex("kernel_addr_c", SD_ANDROID_KERNEL_C);
	printf("sd_first: Android start from %s (boot, vendor_boot)\n", what);
	rockchip_set_bootdev(sd);

	ret = android_bootloader_boot_flow(sd, SD_ANDROID_KERNEL);

	/* only reached if the Android start failed: back to the eMMC state for extlinux and boot_android */
	printf("sd_first: Android start from %s failed (%d)\n", what, ret);
	if (sd_android_emmc)
		rockchip_set_bootdev(sd_android_emmc);
	sd_android_emmc = NULL;
	/* MEM_KERNEL at the address this attempt used (page size, lz4), else the next attempt finds it taken */
	addr = env_get_ulong("android_addr_r", 16, 0);
	for (i = 0; i < ARRAY_SIZE(sd_android_vars); i++)
		if (!strcmp(sd_android_vars[i], "android_addr_r"))
			break;
	if (addr && (i == ARRAY_SIZE(sd_android_vars) || !save[i] || simple_strtoul(save[i], NULL, 16) != addr))
		sysmem_free(addr);
	/* lz4: the unpacked kernel was reserved as MEM_UNCOMP_KERNEL at kernel_addr_r */
	if (addr > SD_ANDROID_KERNEL_C - 0x10000 && addr < SD_ANDROID_KERNEL_C)
		sysmem_free(SD_ANDROID_KERNEL);
	sysmem_free(SD_ANDROID_RAMDISK);		/* MEM_RAMDISK (error message if not allocated yet) */
	env_set("sd_android", NULL);
	for (i = 0; i < ARRAY_SIZE(sd_android_vars); i++) {
		env_set(sd_android_vars[i], save[i]);
		free(save[i]);
	}

	return CMD_RET_SUCCESS;
}

static int do_sd_android(cmd_tbl_t *cmdtp, int flag, int argc, char * const argv[])
{
	env_set("xbc_boot_devices", "fe320000.mmc");
	own_android(blk_get_devnum_by_type(IF_TYPE_MMC, 1), "SD");
	env_set("xbc_boot_devices", NULL);

	return CMD_RET_SUCCESS;
}

/* extended-px6: the same from the eMMC (the boot device here), normal boot mode only */
static int do_emmc_android(cmd_tbl_t *cmdtp, int flag, int argc, char * const argv[])
{
	int mode = rockchip_get_boot_mode();

	if (mode == BOOT_MODE_RECOVERY) {
		printf("emmc_android: boot mode %d, skipped\n", mode);
		return CMD_RET_SUCCESS;
	}

	env_set("xbc_boot_devices", "fe330000.mmc");
	own_android(rockchip_get_bootdev(), "eMMC");
	env_set("xbc_boot_devices", NULL);

	return CMD_RET_SUCCESS;
}

/* extended-px6: last stage of the boot chain, reboot into the eMMC recovery (normal boot mode only) */
static int do_recovery_last(cmd_tbl_t *cmdtp, int flag, int argc, char * const argv[])
{
	struct blk_desc *emmc = rockchip_get_bootdev();
	int mode = rockchip_get_boot_mode();
	disk_partition_t part;
	char *buf;
	int ok;

	if (mode == BOOT_MODE_RECOVERY)
		return CMD_RET_SUCCESS;
	if (!emmc || part_get_info_by_name(emmc, "recovery", &part) < 0)
		return CMD_RET_SUCCESS;
	buf = memalign(ARCH_DMA_MINALIGN, part.blksz);
	if (!buf)
		return CMD_RET_SUCCESS;
	ok = blk_dread(emmc, part.start, 1, buf) == 1 &&
	     !memcmp(buf, ANDR_BOOT_MAGIC, ANDR_BOOT_MAGIC_SIZE);
	free(buf);
	if (!ok) {
		printf("recovery_last: no boot image in recovery\n");
		return CMD_RET_SUCCESS;
	}
	printf("recovery_last: nothing booted, rebooting into recovery\n");
	writel(BOOT_RECOVERY, (void *)CONFIG_ROCKCHIP_BOOT_MODE_REG);
	do_reset(NULL, 0, 0, NULL);

	return CMD_RET_SUCCESS;
}

U_BOOT_CMD(recovery_last, 1, 0, do_recovery_last,
	   "reboot into the eMMC recovery if nothing else booted (normal boot mode only)",
	   "");

U_BOOT_CMD(emmc_android, 1, 0, do_emmc_android,
	   "boot Android (boot + vendor_boot) from the eMMC like sd_android, normal boot mode only, returns on failure",
	   "");

/* extended-px6: rescue card, first step of the boot chain in every boot mode */
#define SD_RESCUE_PART	"rescue"

static int do_sd_rescue(cmd_tbl_t *cmdtp, int flag, int argc, char * const argv[])
{
	struct blk_desc *sd = blk_get_devnum_by_type(IF_TYPE_MMC, 1);
	struct andr_img_hdr *hdr;
	disk_partition_t part;
	char *buf;
	int ok;

	if (!sd || part_get_info_by_name(sd, SD_RESCUE_PART, &part) < 0)
		return CMD_RET_SUCCESS;
	buf = memalign(ARCH_DMA_MINALIGN, part.blksz);
	if (!buf)
		return CMD_RET_SUCCESS;
	hdr = (struct andr_img_hdr *)buf;
	ok = blk_dread(sd, part.start, 1, buf) == 1 &&
	     !memcmp(hdr->magic, ANDR_BOOT_MAGIC, ANDR_BOOT_MAGIC_SIZE) &&
	     hdr->header_version < 3 && hdr->page_size >= 512;
	free(buf);
	if (!ok) {
		printf("sd_rescue: partition %s without boot image v0-v2, ignored\n", SD_RESCUE_PART);
		return CMD_RET_SUCCESS;
	}

	printf("sd_rescue: rescue card, recovery from SD\n");
	env_set("sd_rescue", SD_RESCUE_PART);
	own_android(sd, "SD (rescue)");
	env_set("sd_rescue", NULL);

	return CMD_RET_SUCCESS;
}

U_BOOT_CMD(sd_rescue, 1, 0, do_sd_rescue,
	   "boot the recovery image in partition \"" SD_RESCUE_PART "\" of the SD card (rescue card), every boot mode",
	   "");

U_BOOT_CMD(sd_android, 1, 0, do_sd_android,
	   "boot Android (boot + vendor_boot) from the SD card (mmc 1), returns on failure",
	   "");

/* extended-px6: show /logo.bmp from the bootable partition of the SD card, if there is one */
static int do_sd_logo(cmd_tbl_t *cmdtp, int flag, int argc, char * const argv[])
{
	struct blk_desc *sd = blk_get_devnum_by_type(IF_TYPE_MMC, 1);
	disk_partition_t info;
	char name[32], part[8];
	int i;

	if (!sd)
		return CMD_RET_SUCCESS;
	for (i = 1; i <= 16; i++) {
		if (part_get_info(sd, i, &info) || !info.bootable)
			continue;
		snprintf(part, sizeof(part), "1:%d", i);
		if (fs_set_blk_dev("mmc", part, FS_TYPE_ANY))
			continue;
		if (!fs_exists("/logo.bmp"))
			continue;
		snprintf(name, sizeof(name), "sd:%d:/logo.bmp", i);
		printf("sd_first: logo from SD partition %d\n", i);
		rockchip_show_bmp(name);
		break;
	}

	return CMD_RET_SUCCESS;
}

U_BOOT_CMD(sd_logo, 1, 0, do_sd_logo,
	   "show /logo.bmp from the bootable partition of the SD card (mmc 1)",
	   "");

U_BOOT_CMD(sd_first, 1, 0, do_sd_first,
	   "try to boot from SD card (mmc 1) before eMMC, normal boot mode only",
	   "");
