/* Orvix OS - CPUID identification, reset and halt */
#include "include/orvix.h"

static char vendor[13];
static char brand[49];
static u32  feat_ecx, feat_edx, feat7_ebx, feat7_ecx, feat_ext;
static u32  max_leaf, max_ext;
static int  have_cpuid;

static inline void cpuid(u32 leaf, u32 *a, u32 *b, u32 *c, u32 *d)
{
	__asm__ volatile("cpuid"
			 : "=a"(*a), "=b"(*b), "=c"(*c), "=d"(*d)
			 : "a"(leaf), "c"(0));
}

/* CPUID exists iff bit 21 of EFLAGS can be toggled. */
static int cpuid_supported(void)
{
	u32 before, after;

	__asm__ volatile(
		"pushfl\n\t"
		"pushfl\n\t"
		"popl %0\n\t"
		"movl %0, %1\n\t"
		"xorl $0x200000, %0\n\t"
		"pushl %0\n\t"
		"popfl\n\t"
		"pushfl\n\t"
		"popl %0\n\t"
		"popfl"
		: "=&r"(after), "=&r"(before));
	return ((before ^ after) & 0x200000) != 0;
}

void cpu_detect(void)
{
	u32 a, b, c, d;
	u32 *p;
	int i;

	strcpy(vendor, "unknown");
	strcpy(brand, "Unidentified x86 CPU");

	have_cpuid = cpuid_supported();
	if (!have_cpuid)
		return;

	cpuid(0, &max_leaf, &b, &c, &d);
	*(u32 *)&vendor[0] = b;
	*(u32 *)&vendor[4] = d;
	*(u32 *)&vendor[8] = c;
	vendor[12] = '\0';

	if (max_leaf >= 1) {
		cpuid(1, &a, &b, &feat_ecx, &feat_edx);
	}

	if (max_leaf >= 7)
		cpuid(7, &a, &feat7_ebx, &feat7_ecx, &d);

	cpuid(0x80000000u, &max_ext, &b, &c, &d);
	if (max_ext >= 0x80000001u && max_ext < 0x80010000u)
		cpuid(0x80000001u, &a, &b, &c, &feat_ext);
	if (max_ext >= 0x80000004u) {
		p = (u32 *)brand;
		for (i = 0; i < 3; i++) {
			cpuid(0x80000002u + (u32)i, &a, &b, &c, &d);
			*p++ = a; *p++ = b; *p++ = c; *p++ = d;
		}
		brand[48] = '\0';
		/* Intel pads the brand string with leading spaces. */
		{
			char *s = brand;
			while (*s == ' ')
				s++;
			if (s != brand)
				memmove(brand, s, strlen(s) + 1);
		}
	} else if (vendor[0]) {
		strcpy(brand, vendor);
	}
}

int cpu_has_pse(void) { return have_cpuid && (feat_edx & (1u << 3)); }
int cpu_has_pat(void) { return have_cpuid && (feat_edx & (1u << 16)); }
int cpu_has_msr(void) { return have_cpuid && (feat_edx & (1u << 5)); }
int cpu_has_tsc(void)    { return (feat_edx >> 4) & 1; }
int cpu_has_rdrand(void) { return (feat_ecx >> 30) & 1; }

int cpu_has_smep(void) { return (feat7_ebx >> 7) & 1; }
int cpu_has_umip(void) { return (feat7_ecx >> 2) & 1; }

/* Pages that hold data and refuse to be run. */
int cpu_has_nx(void)
{
	return cpu_has_msr() && (feat_edx & (1u << 6)) &&
	       (feat_ext & (1u << 20));
}

/* Doom is floating point throughout -- the renderer's whole coordinate
 * system is fixed point built on it -- so this is the one feature whose
 * absence stops an application rather than slowing it down. A machine
 * without CPUID predates the 486DX and so predates an on-chip x87;
 * calling it absent is the safe answer. */
int cpu_has_fpu(void) { return have_cpuid && (feat_edx & (1u << 0)); }

/* Turn the x87 on.
 *
 * After reset CR0 has EM set on some parts, which makes every floating
 * point instruction trap to the "device not available" exception rather
 * than execute -- and Orvix has no emulator behind that exception, so
 * the first thing Doom did would be a fault. Clearing EM and setting MP
 * and NE says: there is real hardware, report its errors as exceptions
 * rather than through the ancient external interrupt line.
 *
 * Returns 0 when there is nothing to turn on. */
int cpu_fpu_init(void)
{
	u32 cr0;

	if (!cpu_has_fpu())
		return 0;

	__asm__ volatile("movl %%cr0, %0" : "=r"(cr0));
	cr0 &= ~(1u << 2);			/* EM: not emulated     */
	cr0 |=  (1u << 1);			/* MP: monitor coprocessor */
	cr0 |=  (1u << 5);			/* NE: native exceptions   */
	__asm__ volatile("movl %0, %%cr0" :: "r"(cr0));

	/* FNINIT rather than FINIT: the non-waiting form, because there is
	 * no previous state worth checking for pending exceptions. */
	__asm__ volatile("fninit");
	return 1;
}

/* ------------------------------------------------------------------ *
 * How fast is this, and is it real?
 *
 * On an iPad there is no processor of the right kind: UTM SE is QEMU
 * reading each instruction and doing what it says, thirty times slower
 * than one would. QEMU says so when asked, but it says the same where it
 * may translate the program first, which is fast enough. So the speed is
 * measured as well, and that is what the decision rests on.
 * ------------------------------------------------------------------ */
/* Million steps a second. A program that is translated does thousands, one
 * that is interpreted a hundred or a few; and so did real processors once,
 * but those had no more pixels to draw than they could. */
#define SLOW_QEMU 700
#define SLOW_REAL 150

static u32 speed;

int cpu_is_qemu(void)
{
	u32 a, b, c, d;

	if (!have_cpuid || !(feat_ecx >> 31))
		return 0;
	cpuid(0x40000000u, &a, &b, &c, &d);
	return b == 0x54474354 && c == 0x43544743 && d == 0x47435447;
}

/* Twenty milliseconds of the simplest loop there is. Needs the timer. */
void cpu_measure(void)
{
	u32 rounds = 0, n;
	u64 t = timer_ticks();

	while (timer_ticks() == t)
		;
	t = timer_ticks();
	while (timer_ticks() - t < 2) {
		n = 1000;
		__asm__ volatile("1: addl $1, %%eax\n\t"
				 "subl $1, %0\n\t"
				 "jnz 1b" : "+r"(n) :: "eax", "cc");
		rounds++;
	}
	speed = rounds * 3 / 20;	/* thousands in 20 ms, to millions */
}

u32 cpu_speed(void) { return speed; }

/* Leave out what only looks nice while something is moving? */
int cpu_light(void)
{
	return cfg(S_SPEED) == 2 ||
	       (cfg(S_SPEED) == 0 && speed &&
		speed < (cpu_is_qemu() ? SLOW_QEMU : SLOW_REAL));
}

const char *cpu_vendor(void) { return vendor; }
const char *cpu_brand(void)  { return brand; }

void cpu_print_features(void)
{
	static const struct { u32 bit; const char *name; int in_ecx; } tbl[] = {
		{ 0,  "fpu",   0 }, { 4,  "tsc",   0 }, { 5,  "msr",   0 },
		{ 6,  "pae",   0 }, { 8,  "cx8",   0 }, { 9,  "apic",  0 },
		{ 11, "sep",   0 }, { 13, "pge",   0 }, { 15, "cmov",  0 },
		{ 19, "clflush",0}, { 23, "mmx",   0 }, { 24, "fxsr",  0 },
		{ 25, "sse",   0 }, { 26, "sse2",  0 }, { 28, "htt",   0 },
		{ 0,  "sse3",  1 }, { 9,  "ssse3", 1 }, { 19, "sse4.1",1 },
		{ 20, "sse4.2",1 }, { 23, "popcnt",1 }, { 25, "aes",   1 },
		{ 28, "avx",   1 }, { 30, "rdrand",1 }, { 31, "hyperv",1 },
	};
	unsigned i;
	int n = 0;

	if (!have_cpuid) {
		kprintf("  CPUID not available\n");
		return;
	}
	kprintf("  features:");
	for (i = 0; i < sizeof(tbl) / sizeof(tbl[0]); i++) {
		u32 reg = tbl[i].in_ecx ? feat_ecx : feat_edx;

		if (reg & (1u << tbl[i].bit)) {
			kprintf(" %s", tbl[i].name);
			if (++n % 10 == 0)
				kprintf("\n           ");
		}
	}
	kprintf("\n");
}

void cpu_reboot(void)
{
	/* Preferred: pulse the 8042 reset line. */
	int guard = 0;

	cli();
	while ((inb(0x64) & 2) && guard++ < 100000)
		;
	outb(0x64, 0xfe);

	/* Next: the ACPI-era reset control register. */
	for (guard = 0; guard < 1000; guard++)
		io_wait();
	outb(0xcf9, 0x06);

	/* Last resort: triple fault with an empty IDT. */
	{
		struct { u16 limit; u32 base; } __attribute__((packed)) z = { 0, 0 };

		__asm__ volatile("lidt %0" :: "m"(z));
		__asm__ volatile("int $0x03");
	}
	for (;;)
		hlt();
}

void cpu_halt(void)
{
	cli();
	for (;;)
		hlt();
}
