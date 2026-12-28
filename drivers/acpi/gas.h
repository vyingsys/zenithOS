#ifndef GENERIC_ADDRESS_STRUCTURE_H
#define GENERIC_ADDRESS_STRUCTURE_H

#include <stdint.h>

#define ADDR_SPACE_ID_MEM 0
#define ADDR_SPACE_ID_IO 1
#define ADDR_SPACE_ID_PCI 2

typedef struct {
    uint8_t  address_space_id;
    uint8_t  register_bit_width;
    uint8_t  register_bit_offset;
    uint8_t  access_size;
    uint64_t address;
} __attribute__((packed)) gas_t;
_Static_assert(sizeof(gas_t) == 12, "sizeof(gas_t) IS NOT 12 BYTES!");

#endif