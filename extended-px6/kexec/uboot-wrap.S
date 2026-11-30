// Wrapper to start U-Boot (linked to 0x200000, not position independent) as an arm64 Image via kexec.
// kexec places the image somewhere >= 0x200000 and jumps to code0 with MMU and D-cache off.
// The trampoline at the end copies u-boot.bin to 0x200000 (destination <= source, forward copy is safe,
// the trampoline sits behind the payload and is not overwritten) and jumps into it.
// Build: as -I <dir with u-boot.bin> uboot-wrap.S -o w.o; ld -Ttext=0 -o w.elf w.o; objcopy -O binary w.elf Image
	.text
	.globl _start
_start:
	b	tramp			// code0
	.word	0			// code1
	.quad	0			// text_offset
	.quad	0x01000000		// image_size: keep 16 MiB free (U-Boot, bss, stack up to 0x400000)
	.quad	0xa			// flags: LE, 4K, beliebige Lage
	.quad	0, 0, 0			// res2-res4
	.ascii	"ARMd"			// magic
	.word	0			// res5
	.balign	64
payload:
	.incbin	"u-boot.bin"
payload_end:
	.balign	8
tramp:
	// marker "T\n" in the ramoops console zone 0x140000 (header DBGC, start = size = 2)
	movz	x6, #0x0014, lsl #16
	movz	w7, #0x4244
	movk	w7, #0x4347, lsl #16
	str	w7, [x6]
	mov	w7, #2
	str	w7, [x6, #4]
	str	w7, [x6, #8]
	mov	w7, #0x0a54		// 'T', '\n'
	strh	w7, [x6, #12]
	dsb	sy
	// clean up the state left by Linux: arch timers off, all GIC interrupts disabled and cleared
	msr	cntv_ctl_el0, xzr
	msr	cntp_ctl_el0, xzr
	mrs	x8, CurrentEL
	cmp	x8, #0x8		// EL2?
	b.ne	3f
	msr	cnthp_ctl_el2, xzr
3:	// boot mode in the PMU-GRF to normal (0x5242c300): after reboot,watchdog it holds c308 and sd_first
	// would skip the SD card. kexec test only, so the test can run remotely from the stock Android.
	movz	x8, #0xff32, lsl #16
	movz	w9, #0xc300
	movk	w9, #0x5242, lsl #16
	str	w9, [x8, #0x300]
	movz	x8, #0xfee0, lsl #16	// GICD 0xfee00000
	mov	w9, #-1
	mov	x10, #0
4:	add	x11, x8, x10
	str	w9, [x11, #0x180]	// GICD_ICENABLERn
	str	w9, [x11, #0x280]	// GICD_ICPENDRn
	add	x10, x10, #4
	cmp	x10, #0x80
	b.lo	4b
	movz	x8, #0xfef1, lsl #16	// GICR0 SGI frame 0xfef10000, stride 0x20000, 6 CPUs
	mov	x10, #6
5:	str	w9, [x8, #0x180]	// GICR_ICENABLER0
	str	w9, [x8, #0x280]	// GICR_ICPENDR0
	add	x8, x8, #0x20000
	subs	x10, x10, #1
	b.ne	5b
	dsb	sy
	adrp	x1, payload
	add	x1, x1, :lo12:payload
	adrp	x3, payload_end
	add	x3, x3, :lo12:payload_end
	movz	x2, #0x0020, lsl #16	// 0x200000
	mov	x4, x2
	cmp	x1, x2
	b.eq	2f
	b.lo	9f			// source below destination: not expected, stop
1:	ldr	x5, [x1], #8
	str	x5, [x2], #8
	cmp	x1, x3
	b.lo	1b
2:	movz	x6, #0x0014, lsl #16	// marker "C\n": copy done, jump follows
	mov	w7, #4
	str	w7, [x6, #4]
	str	w7, [x6, #8]
	mov	w7, #0x0a43		// 'C', '\n'
	strh	w7, [x6, #14]
	dsb	sy
	ic	iallu
	dsb	sy
	isb
	mov	x0, #0
	mov	x1, #0
	mov	x2, #0
	mov	x3, #0
	br	x4
9:	wfe
	b	9b
	.balign	4096
