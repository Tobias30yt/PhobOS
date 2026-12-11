#ifndef PH_VMM_H
#define PH_VMM_H
#include <stdint.h>
int vmm_init(void);
int vmm_test(void);
void *vmm_map_mmio(uint64_t physical_address, uint64_t size);
#endif
/* The directory gets the final word. It has been waiting patiently. */
