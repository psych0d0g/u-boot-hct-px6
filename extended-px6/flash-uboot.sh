#!/bin/bash
# Back up or write the uboot partition of an HCT PX6 unit over adb (rooted stock Android).
#
#   ADB=<serial> extended-px6/flash-uboot.sh backup <file>          read /dev/block/by-name/uboot into <file>
#   ADB=<serial> extended-px6/flash-uboot.sh write <uboot.img> <backup>
#
# write: checks root, that by-name/uboot exists and is 4 MiB, and that its current content is either <backup>
# or one of $ALLOW_SHA (space separated sha256 of images you flashed before). Pushes both images, verifies their
# checksums on the device, writes, drops caches, reads back and compares. On a mismatch it immediately writes
# <backup> back and verifies it. It never reboots. Keep the unit powered during the run.
#
# THERE IS NO SOFTWARE WAY BACK IF THE WRITTEN U-BOOT DOES NOT START. Test first (see docs/testing.md).
set -u
: "${ADB:?set ADB to the adb serial, e.g. ADB=<ip>:5555}"
A="adb -s $ADB"; P=/dev/block/by-name/uboot; D=/data/local/tmp/flash-uboot
log() { echo "$(date +%T) $*"; }
dev() { timeout ${2:-30} $A shell "$1" | tr -d '\r'; }
need_root() {
	timeout 15 $A root >/dev/null 2>&1; timeout 10 adb connect "$ADB" >/dev/null 2>&1 || true
	[ "$(dev 'id -u')" = 0 ] || { log "no root on $ADB"; exit 1; }
	R=$(dev "readlink -f $P"); SZ=$(dev "blockdev --getsize64 $P")
	log "$P -> $R, $SZ bytes"
	[ "$SZ" = 4194304 ] || { log "unexpected partition size, abort"; exit 1; }
}
case "${1:-}" in
backup)
	OUTF=${2:?file missing}; need_root
	dev "mkdir -p $D; dd if=$P of=$D/backup.img bs=1048576 count=4 2>/dev/null; sha256sum $D/backup.img"
	timeout 60 $A pull $D/backup.img "$OUTF" >/dev/null
	log "saved $OUTF $(sha256sum "$OUTF" | cut -d' ' -f1)"
	dev "rm -f $D/backup.img" >/dev/null ;;
write)
	SRC=${2:?uboot.img missing}; BAK=${3:?backup missing}
	SRC_SHA=$(sha256sum "$SRC" | cut -d' ' -f1); BAK_SHA=$(sha256sum "$BAK" | cut -d' ' -f1)
	[ "$(stat -c %s "$SRC")" = 4194304 ] && [ "$(stat -c %s "$BAK")" = 4194304 ] || { log "images must be 4 MiB"; exit 1; }
	need_root
	CUR=$(dev "dd if=$P bs=1048576 count=4 2>/dev/null | sha256sum" | cut -d' ' -f1)
	log "current $CUR"
	[ "$CUR" = "$SRC_SHA" ] && { log "already written, nothing to do"; exit 0; }
	case " $BAK_SHA ${ALLOW_SHA:-} " in *" $CUR "*) ;; *) log "current content is neither the backup nor in ALLOW_SHA, abort"; exit 1;; esac
	dev "mkdir -p $D" >/dev/null
	timeout 60 $A push "$SRC" $D/target.img >/dev/null 2>&1; timeout 60 $A push "$BAK" $D/backup.img >/dev/null 2>&1
	[ "$(dev "sha256sum $D/target.img" | cut -d' ' -f1)" = "$SRC_SHA" ] || { log "target.img wrong on device, abort"; exit 1; }
	[ "$(dev "sha256sum $D/backup.img" | cut -d' ' -f1)" = "$BAK_SHA" ] || { log "backup.img wrong on device, abort"; exit 1; }
	wr() { dev "dd if=$1 of=$P bs=1048576 count=4 2>/dev/null; sync; blockdev --flushbufs $P; echo 3 > /proc/sys/vm/drop_caches" 60 >/dev/null
	       dev "dd if=$P bs=1048576 count=4 2>/dev/null | sha256sum" | cut -d' ' -f1; }
	log "writing $SRC_SHA"
	GOT=$(wr $D/target.img); log "read back $GOT"
	[ "$GOT" = "$SRC_SHA" ] && { log "OK. Reboot by hand."; exit 0; }
	log "MISMATCH, writing the backup back"
	GOT=$(wr $D/backup.img); log "read back $GOT"
	[ "$GOT" = "$BAK_SHA" ] && log "backup restored, do not reboot before the cause is known" \
		|| log "BACKUP NOT RESTORED ($GOT). Keep the unit running and powered."
	exit 1 ;;
*) sed -n '2,12p' "$0"; exit 1 ;;
esac
