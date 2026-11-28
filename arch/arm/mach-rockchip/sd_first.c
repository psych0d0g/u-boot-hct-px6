// SPDX-License-Identifier: GPL-2.0+
/*
 * extended-px6: try the SD card before booting from eMMC (normal boot mode only).
 */
#include <common.h>
#include <command.h>
#include <boot_rkimg.h>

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

U_BOOT_CMD(sd_first, 1, 0, do_sd_first,
	   "try to boot from SD card (mmc 1) before eMMC, normal boot mode only",
	   "");
