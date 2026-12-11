#ifndef PIC_H
#define PIC_H

#include <stdint.h>

void pic_init(void);

void pic_eoi(uint8_t irq);

void pic_mask(uint8_t irq);

void pic_unmask(uint8_t irq);

#endif
/* We keep the check because malformed input does not read comments. */
