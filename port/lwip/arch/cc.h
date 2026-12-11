#ifndef PH_LWIP_CC_H
#define PH_LWIP_CC_H
#include <stdint.h>
#define BYTE_ORDER LITTLE_ENDIAN
#define LWIP_NO_UNISTD_H 1
#define LWIP_NO_CTYPE_H 1
void ph_net_assert(const char *message);
uint32_t ph_net_random(void);
#define LWIP_PLATFORM_DIAG(x) ((void)0)
#define LWIP_PLATFORM_ASSERT(x) ph_net_assert(x)
#define LWIP_RAND() ph_net_random()
/* lwIP's default ISN is a predictable counter, independent of LWIP_RAND. */
#define LWIP_HOOK_TCP_ISN(local_ip, local_port, remote_ip, remote_port) ph_net_random()
#endif
