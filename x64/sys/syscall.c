// SPDX-License-Identifier: GPL-2.0-only
#include "syscall.h"
#include <zos/fb.h>

static uint64_t sys_write(uint64_t a1, uint64_t a2, uint64_t a3) {
    if(a1 == 1) {
        char kbuf[256];
        
        uint64_t max_bytes = (a3 < 255) ? a3 : 255;
        
        char* user_ptr = (char*)a2;
        for(uint64_t i = 0; i < max_bytes; i++) {
            kbuf[i] = user_ptr[i];
        }
        
        kbuf[max_bytes] = '\0';
        printf(kbuf); 
        
        return max_bytes;
    }
    return 0;
}

uint64_t syscall_handler(uint64_t number, uint64_t a1, uint64_t a2, uint64_t a3) {
    switch(number) {
        case SYSCALL_WRITE: {
            return sys_write(a1, a2, a3);
        }
        default: {
            printf("\n@f[SYSCALL]: Received unknown syscall, aborting request");
            return 0xFFFFFFFFFFFFFFFF;
        }
    }
}