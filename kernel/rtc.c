/* Orvix OS - CMOS real-time clock */
#include "include/orvix.h"

#define CMOS_ADDR 0x70
#define CMOS_DATA 0x71

static u8 cmos_read(u8 reg)
{
	outb(CMOS_ADDR, reg);
	io_wait();
	return inb(CMOS_DATA);
}

static int update_in_progress(void)
{
	return cmos_read(0x0a) & 0x80;
}

/* The seconds register as it stands, for noticing that time has passed;
 * -1 while the clock is busy changing it. */
int rtc_second(void)
{
	return update_in_progress() ? -1 : cmos_read(0x00);
}

static u8 bcd2bin(u8 v)
{
	return (u8)((v & 0x0f) + ((v >> 4) * 10));
}

void rtc_read(struct rtc_time *t)
{
	u8 sec, min, hour, day, mon, yr, cent, regb;
	u8 lsec, lmin, lhour, lday, lmon, lyr;
	int guard = 0;

	while (update_in_progress() && guard++ < 1000000)
		;

	sec = cmos_read(0x00); min = cmos_read(0x02); hour = cmos_read(0x04);
	day = cmos_read(0x07); mon = cmos_read(0x08); yr   = cmos_read(0x09);
	cent = cmos_read(0x32);

	/* Read twice: if the clock ticked mid-read, take the second pass. */
	do {
		lsec = sec; lmin = min; lhour = hour;
		lday = day; lmon = mon; lyr = yr;

		while (update_in_progress() && guard++ < 1000000)
			;
		sec = cmos_read(0x00); min = cmos_read(0x02);
		hour = cmos_read(0x04); day = cmos_read(0x07);
		mon = cmos_read(0x08);  yr = cmos_read(0x09);
	} while ((lsec != sec || lmin != min || lhour != hour ||
		  lday != day || lmon != mon || lyr != yr) && guard++ < 100);

	regb = cmos_read(0x0b);

	if (!(regb & 0x04)) {			/* values are BCD */
		sec = bcd2bin(sec); min = bcd2bin(min);
		hour = (u8)(((hour & 0x0f) + (((hour & 0x70) >> 4) * 10)) |
			    (hour & 0x80));
		day = bcd2bin(day); mon = bcd2bin(mon); yr = bcd2bin(yr);
		cent = bcd2bin(cent);
	}

	if (!(regb & 0x02) && (hour & 0x80))	/* 12-hour clock, PM set */
		hour = (u8)(((hour & 0x7f) + 12) % 24);

	t->sec = sec; t->min = min; t->hour = hour;
	t->day = day; t->month = mon;
	t->year = (cent >= 19 && cent <= 21) ? (u16)(cent * 100 + yr)
					     : (u16)(2000 + yr);
}
