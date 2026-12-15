#ifndef __CAPTIVE_DNS_H__
#define __CAPTIVE_DNS_H__

#include "../new_common.h"

#if ENABLE_WIFI_SETUP
// Answers every DNS query from setup AP clients
// with the module's own address, so phones open the setup page.
// Stops by itself once the access point closes.
void CaptiveDNS_Start(void);
void CaptiveDNS_RunQuickTick(void);
// Returns the reply length for a query, or 0 for a packet that gets no reply.
// A queries are answered with ip; other types get an empty answer, so clients fall back to A.
int CaptiveDNS_BuildReply(const byte *query, int queryLen, byte *reply, int replyMax, const byte ip[4]);
#endif

#endif
