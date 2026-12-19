#ifndef IPI_H
#define IPI_H

#include <stdint.h>

int ipi_call(uint32_t dest_id, void (*func)(void* arg), void* arg);

#endif
