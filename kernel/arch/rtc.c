#include "arch.h"
#include "io.h"

static u8 cmos_read(u8 reg) {
    outb(0x70, reg);
    return inb(0x71);
}

static int rtc_updating(void) {
    outb(0x70, 0x0A);
    return inb(0x71) & 0x80;
}

static u8 bcd_to_bin(u8 v) {
    return (u8)((v & 0x0F) + ((v >> 4) * 10));
}

static int is_leap(u16 y) {
    return (y % 4 == 0 && y % 100 != 0) || (y % 400 == 0);
}

static const int mdays[12] = {31,28,31,30,31,30,31,31,30,31,30,31};

u64 rtc_unix_time(void) {
    u8 sec, min, hour, day, month, year, weekday;
    u8 regB;

    while (rtc_updating()) {}
    sec = cmos_read(0x00);
    min = cmos_read(0x02);
    hour = cmos_read(0x04);
    weekday = cmos_read(0x06);
    day = cmos_read(0x07);
    month = cmos_read(0x08);
    year = cmos_read(0x09);
    regB = cmos_read(0x0B);

    if (!(regB & 0x04)) {
        sec = bcd_to_bin(sec);
        min = bcd_to_bin(min);
        hour = bcd_to_bin(hour & 0x7F) | (hour & 0x80);
        day = bcd_to_bin(day);
        month = bcd_to_bin(month);
        year = bcd_to_bin(year);
    }
    if (!(regB & 0x02) && (hour & 0x80)) {
        hour = (u8)(((hour & 0x7F) + 12) % 24);
    }
    u16 full_year = 2000 + year;
    (void)weekday;

    u64 days = 0;
    for (u16 y = 1970; y < full_year; y++) days += is_leap(y) ? 366 : 365;
    for (int m = 1; m < month; m++) {
        days += mdays[m - 1];
        if (m == 2 && is_leap(full_year)) days++;
    }
    days += day - 1;
    return days * 86400ULL + (u64)hour * 3600 + (u64)min * 60 + sec;
}

static int wday_of(u16 year, u8 month, u8 day) {
    static const int t[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    if (month < 3) year -= 1;
    return (int)((year + year / 4 - year / 100 + year / 400 + t[month - 1] + day) % 7);
}

void rtc_read_parts(int *year, int *month, int *day, int *hour, int *min, int *sec, int *wday) {
    u8 s, mi, h, d, mo, y, regB;
    while (rtc_updating()) {}
    s = cmos_read(0x00);
    mi = cmos_read(0x02);
    h = cmos_read(0x04);
    d = cmos_read(0x07);
    mo = cmos_read(0x08);
    y = cmos_read(0x09);
    regB = cmos_read(0x0B);
    if (!(regB & 0x04)) {
        s = bcd_to_bin(s);
        mi = bcd_to_bin(mi);
        h = bcd_to_bin(h & 0x7F) | (h & 0x80);
        d = bcd_to_bin(d);
        mo = bcd_to_bin(mo);
        y = bcd_to_bin(y);
    }
    if (!(regB & 0x02) && (h & 0x80)) h = (u8)(((h & 0x7F) + 12) % 24);
    *year = 2000 + y;
    *month = mo;
    *day = d;
    *hour = h;
    *min = mi;
    *sec = s;
    if (wday) *wday = wday_of((u16)*year, (u8)*month, (u8)d);
}
