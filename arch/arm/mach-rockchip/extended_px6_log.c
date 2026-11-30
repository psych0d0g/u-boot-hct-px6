// SPDX-License-Identifier: GPL-2.0+
/*
 * extended-px6: pass the U-Boot console log to the kernel.
 *
 * CONFIG_EXTENDED_PX6_RAMLOG copies every console character into the ramoops
 * console zone at 0x140000 (persistent_ram_buffer: "DBGC", start, size, data).
 * Right before the kernel starts, this copies that log into the kernel device
 * tree as /chosen/extended-px6,u-boot-log (NUL-terminated string).
 */
#include <common.h>
#include <fdt_support.h>
#include <linux/libfdt.h>

#define EXT_RAMLOG_BASE		0x140000UL
#define EXT_RAMLOG_MAX		(0x40000UL - 12)
#define EXT_RAMLOG_SIG		0x43474244	/* DBGC */
#define EXT_LOG_PROP		"extended-px6,u-boot-log"
#define EXT_LOG_MAX		(32 * 1024)	/* keep the tail if the log is longer */

int rk_board_fdt_fixup(void *blob)
{
	const u32 *h = (const u32 *)EXT_RAMLOG_BASE;
	const char *data = (const char *)(EXT_RAMLOG_BASE + 12);
	u32 len;
	int node, ret;

	if (h[0] != EXT_RAMLOG_SIG)
		return 0;
	len = h[2];
	if (!len || len > EXT_RAMLOG_MAX)
		return 0;
	if (len > EXT_LOG_MAX) {
		data += len - EXT_LOG_MAX;
		len = EXT_LOG_MAX;
	}

	ret = fdt_increase_size(blob, len + 256);
	if (ret) {
		printf("u-boot-log: no room in fdt (%d)\n", ret);
		return 0;
	}
	node = fdt_find_or_add_subnode(blob, 0, "chosen");
	if (node < 0)
		return 0;
	ret = fdt_setprop(blob, node, EXT_LOG_PROP, data, len);
	if (!ret)
		ret = fdt_appendprop(blob, node, EXT_LOG_PROP, "", 1);
	if (ret)
		printf("u-boot-log: %s\n", fdt_strerror(ret));

	return 0;
}
