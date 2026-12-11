#ifndef PH_RTL8139_H
#define PH_RTL8139_H
#include <stddef.h>
#include <stdint.h>
int rtl8139_init(uint8_t mac[6]);
int rtl8139_link(void);
int rtl8139_send(const void *frame, size_t length);
void rtl8139_poll(void (*receive)(const void *, size_t));
void rtl8139_stats(uint32_t *received, uint32_t *sent, uint32_t *dropped);
#endif
