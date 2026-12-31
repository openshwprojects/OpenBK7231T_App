#include "captive_dns.h"

#if ENABLE_WIFI_SETUP

#define DNS_PORT 53
#define DNS_HEADER_SIZE 12
#define DNS_TYPE_A 1
#define DNS_CLASS_IN 1
// clients should ask again soon after setup, when the real DNS takes over
#define DNS_ANSWER_TTL 10

static int CaptiveDNS_Read16(const byte *p) {
	return (p[0] << 8) | p[1];
}

static byte *CaptiveDNS_Write16(byte *p, int value) {
	p[0] = value >> 8;
	p[1] = value;
	return p + 2;
}

int CaptiveDNS_BuildReply(const byte *query, int queryLen, byte *reply, int replyMax, const byte ip[4]) {
	int pos = DNS_HEADER_SIZE;
	int questionEnd;
	bool answerA;
	byte *p;

	// a standard query (QR 0, opcode 0) with exactly one question
	if (queryLen < DNS_HEADER_SIZE || (query[2] & 0xF8) != 0 || CaptiveDNS_Read16(query + 4) != 1) {
		return 0;
	}
	while (pos < queryLen && query[pos] != 0) {
		// compression pointers never appear in a question
		if ((query[pos] & 0xC0) != 0) {
			return 0;
		}
		pos += query[pos] + 1;
	}
	questionEnd = pos + 1 + 4;
	if (questionEnd > queryLen) {
		return 0;
	}
	answerA = CaptiveDNS_Read16(query + pos + 1) == DNS_TYPE_A && CaptiveDNS_Read16(query + pos + 3) == DNS_CLASS_IN;
	if (questionEnd + (answerA ? 16 : 0) > replyMax) {
		return 0;
	}

	memcpy(reply, query, questionEnd);
	// response, recursion desired copied from
	// the query, recursion available, no error
	reply[2] = 0x80 | (query[2] & 0x01);
	reply[3] = 0x80;
	CaptiveDNS_Write16(reply + 6, answerA ? 1 : 0);
	CaptiveDNS_Write16(reply + 8, 0);
	CaptiveDNS_Write16(reply + 10, 0);
	if (!answerA) {
		return questionEnd;
	}
	p = reply + questionEnd;
	// the name is a pointer to the question's name at offset 12
	p = CaptiveDNS_Write16(p, 0xC000 | DNS_HEADER_SIZE);
	p = CaptiveDNS_Write16(p, DNS_TYPE_A);
	p = CaptiveDNS_Write16(p, DNS_CLASS_IN);
	p = CaptiveDNS_Write16(p, 0);
	p = CaptiveDNS_Write16(p, DNS_ANSWER_TTL);
	p = CaptiveDNS_Write16(p, 4);
	memcpy(p, ip, 4);
	return questionEnd + 16;
}

#if PLATFORM_BL602
#include "../logging/logging.h"
#include "lwip/sockets.h"
#include <wifi_mgmr_ext.h>

// RFC 1035 caps a UDP DNS message at 512 bytes
#define DNS_MESSAGE_MAX 512

static int g_dnsSocket = -1;

void CaptiveDNS_Start(void) {
	struct sockaddr_in addr;
	int fd;

	if (g_dnsSocket >= 0) {
		return;
	}
	fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	if (fd < 0) {
		ADDLOG_ERROR(LOG_FEATURE_HTTP, "Captive DNS: no socket");
		return;
	}
	memset(&addr, 0, sizeof(addr));
	addr.sin_family = AF_INET;
	addr.sin_addr.s_addr = htonl(INADDR_ANY);
	addr.sin_port = htons(DNS_PORT);
	if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0 || lwip_fcntl(fd, F_SETFL, O_NONBLOCK) < 0) {
		ADDLOG_ERROR(LOG_FEATURE_HTTP, "Captive DNS: cannot listen on port %i", DNS_PORT);
		lwip_close(fd);
		return;
	}
	// Published last: the quick tick reads it from another task,
	// and a blocking recvfrom would stall that task.
	g_dnsSocket = fd;
	ADDLOG_INFO(LOG_FEATURE_HTTP, "Captive DNS: answering on port %i", DNS_PORT);
}

static void CaptiveDNS_Stop(void) {
	lwip_close(g_dnsSocket);
	g_dnsSocket = -1;
	ADDLOG_INFO(LOG_FEATURE_HTTP, "Captive DNS: stopped");
}

void CaptiveDNS_RunQuickTick(void) {
	// static: the quick tick's task has little stack to spare
	static byte query[DNS_MESSAGE_MAX];
	static byte reply[DNS_MESSAGE_MAX];
	struct sockaddr_in from;
	socklen_t fromLen = sizeof(from);
	uint32_t ip, gw, mask;
	int queryLen, replyLen;

	if (g_dnsSocket < 0) {
		return;
	}
	// on the home network the module must not answer for other names
	if (!Main_IsOpenAccessPointMode()) {
		CaptiveDNS_Stop();
		return;
	}
	queryLen = recvfrom(g_dnsSocket, query, sizeof(query), 0, (struct sockaddr *)&from, &fromLen);
	if (queryLen <= 0) {
		return;
	}
	// Not HAL_GetMyIPString: it formats through inet_ntoa's
	// static buffer, which HTTP threads share.
	wifi_mgmr_ap_ip_get(&ip, &gw, &mask);
	if (ip == 0) {
		return;
	}
	replyLen = CaptiveDNS_BuildReply(query, queryLen, reply, sizeof(reply), (const byte *)&ip);
	if (replyLen > 0) {
		sendto(g_dnsSocket, reply, replyLen, 0, (struct sockaddr *)&from, fromLen);
	}
}
#else
void CaptiveDNS_Start(void) {
}

void CaptiveDNS_RunQuickTick(void) {
}
#endif

#endif
