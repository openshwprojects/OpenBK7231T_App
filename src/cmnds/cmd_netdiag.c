#include "../obk_config.h" // IWYU pragma: keep

#if ENABLE_NET_DIAG

#include "../logging/logging.h"
#include "../new_common.h"
#include "cmd_public.h"
#include "lwip/memp.h"
#include "lwip/stats.h"

int g_netDiagHttp = 0;

// Each HTTP client thread owns its socket until it closes it,
// so indexing by fd keeps concurrent replies apart without locking.
#define NETDIAG_MAX_FD 32

typedef struct {
	int bytes;
	int calls;
	int failures;
} netDiagSends_t;

static netDiagSends_t g_netDiagSends[NETDIAG_MAX_FD];

void NetDiag_CountSend(int fd, int sent) {
	if (fd < 0 || fd >= NETDIAG_MAX_FD) {
		return;
	}
	g_netDiagSends[fd].calls++;
	if (sent < 0) {
		g_netDiagSends[fd].failures++;
	} else {
		g_netDiagSends[fd].bytes += sent;
	}
}

void NetDiag_TakeSends(int fd, int *bytes, int *calls, int *failures) {
	*bytes = *calls = *failures = -1;
	if (fd < 0 || fd >= NETDIAG_MAX_FD) {
		return;
	}
	*bytes = g_netDiagSends[fd].bytes;
	*calls = g_netDiagSends[fd].calls;
	*failures = g_netDiagSends[fd].failures;
	memset(&g_netDiagSends[fd], 0, sizeof(g_netDiagSends[fd]));
}

static const char *const g_poolNames[] = {
#define LWIP_MEMPOOL(name, num, size, desc) #name,
#include "lwip/priv/memp_std.h"
};

static void NetDiag_PrintTasks(void) {
	char *list;
	char *line;
	char *next;
	// vTaskList takes no buffer size and writes about 40 characters per task;
	// the headroom covers tasks created between counting and listing
	int size = ((int)uxTaskGetNumberOfTasks() + 8) * 48 + 1;

	list = (char *)malloc(size);
	if (list == 0) {
		ADDLOG_ERROR(LOG_FEATURE_CMD, "NetDiag: no memory for %i task list bytes", size);
		return;
	}
	vTaskList(list);
	for (line = list; *line; line = next) {
		next = strchr(line, '\n');
		if (next == 0) {
			next = line + strlen(line);
		} else {
			*next++ = 0;
		}
		ADDLOG_INFO(LOG_FEATURE_CMD, "NetDiag task %s", line);
	}
	free(list);
}

static commandResult_t CMD_NetDiag(const void *context, const char *cmd, const char *args, int cmdFlags) {
	int i;

	Tokenizer_TokenizeString(args, 0);
	if (Tokenizer_GetArgsCount() >= 2 && !stricmp(Tokenizer_GetArg(0), "http")) {
		g_netDiagHttp = Tokenizer_GetArgInteger(1);
		return CMD_RES_OK;
	}

	ADDLOG_INFO(LOG_FEATURE_CMD, "NetDiag heap %u min %u tasks %u lwipmem %u/%u max %u err %u",
				(unsigned)xPortGetFreeHeapSize(), (unsigned)xPortGetMinimumEverFreeHeapSize(),
				(unsigned)uxTaskGetNumberOfTasks(), (unsigned)lwip_stats.mem.used,
				(unsigned)lwip_stats.mem.avail, (unsigned)lwip_stats.mem.max, (unsigned)lwip_stats.mem.err);
	for (i = 0; i < MEMP_MAX; i++) {
		const struct stats_mem *pool = lwip_stats.memp[i];
		if (pool && (pool->used || pool->err)) {
			ADDLOG_INFO(LOG_FEATURE_CMD, "NetDiag pool %s %u/%u max %u err %u", g_poolNames[i],
						(unsigned)pool->used, (unsigned)pool->avail, (unsigned)pool->max, (unsigned)pool->err);
		}
	}
	ADDLOG_INFO(LOG_FEATURE_CMD, "NetDiag tcp xmit %u recv %u drop %u memerr %u rterr %u, link xmit %u recv %u drop %u err %u",
				(unsigned)lwip_stats.tcp.xmit, (unsigned)lwip_stats.tcp.recv, (unsigned)lwip_stats.tcp.drop,
				(unsigned)lwip_stats.tcp.memerr, (unsigned)lwip_stats.tcp.rterr, (unsigned)lwip_stats.link.xmit,
				(unsigned)lwip_stats.link.recv, (unsigned)lwip_stats.link.drop, (unsigned)lwip_stats.link.err);

	if (Tokenizer_GetArgsCount() >= 1 && !stricmp(Tokenizer_GetArg(0), "tasks")) {
		NetDiag_PrintTasks();
	}
	return CMD_RES_OK;
}

void CMD_InitNetDiag(void) {
	// clang-format off
	//cmddetail:{"name":"NetDiag","args":"[Optional tasks, or http 0/1]",
	//cmddetail:"descr":"Logs heap, lwIP pool and TCP counters; 'tasks' adds the FreeRTOS task list, 'http 1' logs each HTTP connection.",
	//cmddetail:"fn":"CMD_NetDiag","file":"cmnds/cmd_netdiag.c","requires":"",
	//cmddetail:"examples":"addRepeatingEvent 2 -1 NetDiag"}
	// clang-format on
	CMD_RegisterCommand("NetDiag", CMD_NetDiag, NULL);
}

#endif
