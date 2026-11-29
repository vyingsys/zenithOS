/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __RTC_INTERNAL_H
#define __RTC_INTERNAL_H

#define SECONDS 0x00
#define MINUTES 0x02
#define HOUR    0x04
#define DAYS    0x07
#define MONTH   0x08
#define YEAR    0x09

#define REG_VAL 0x71
#define REG_SEL 0x70
#define REG_STS 0x0B
#define REG_UPD 0x0A

#define BCD_BIN(bcd) ((((bcd) & 0xF0) >> 4) * 10 + ((bcd) & 0x0F))

#endif