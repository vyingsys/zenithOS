/* SPDX-License-Identifier: GPL-2.0-only */
#include "rtc.h"
#include <stdint.h>
#include <zos/io.h>
#include <zos/fb.h>

static uint8_t is_rtc_updt(void) {
    outb(REG_SEL, REG_UPD);
    return (inb(REG_VAL) & 0x80);
}

static uint8_t rtc_read(uint8_t reg) {
    outb(REG_SEL, reg);
    return inb(REG_VAL);
}

void get_rtc(void) {
    while(is_rtc_updt()) {}
    uint8_t s = rtc_read(SECONDS);
    uint8_t m = rtc_read(MINUTES);
    uint8_t h = rtc_read(HOUR);
    uint8_t d = rtc_read(DAYS);
    uint8_t mo = rtc_read(MONTH);
    uint8_t y = rtc_read(YEAR);
    uint8_t reg_b = rtc_read(REG_STS);
    if(!(reg_b & 0x04)) {
        s = BCD_BIN(s);
        m = BCD_BIN(m);
        h = BCD_BIN(h);
        d = BCD_BIN(d);
        mo = BCD_BIN(mo);
        y = BCD_BIN(y);
    }
    uint8_t offset = 0x2;
    if(!(reg_b & 0x02) && (h & 0x80)) {
        h = ((h & 0x7F) + 12) % 24;
    }
    printf("\n@s[RTC]: Boot time: ");
    if(d < 10) {
        printf("0");
    }
    printf("%d/", d);

    if(mo < 10) {
        printf("0");
    }
    printf("%d/", mo);

    if(y < 10) {
        printf("0");
    } 
    printf("%d at ", y);

    if(h < 10) {
        printf("0");
    } 
    printf("%d:", (h + offset) % 24);

    if(m < 10) {
        printf("0");
    }
    printf("%d:", m);

    if(s < 10) {
        printf("0");
    }
    printf("%d", s);
}
