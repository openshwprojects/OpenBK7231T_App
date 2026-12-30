#ifdef WINDOWS

#include "selftest_local.h"
#include "../cJSON/cJSON.h"

void Test_JSON_Lib() {
	int i;
	cJSON* root;
	cJSON* stats;
	char *msg;
	float dailyStats[4] = { 00000095.44071197,00000171.84954833,00000181.58737182,00000331.35061645 };

	root = cJSON_CreateObject();
	{
		stats = cJSON_CreateArray();
		for (i = 0; i < 4; i++)
		{
			cJSON_AddItemToArray(stats, cJSON_CreateNumber(dailyStats[i]));
		}
		cJSON_AddItemToObject(root, "consumption_daily", stats);
	}

	msg = cJSON_PrintUnformatted(root);
	cJSON_Delete(root);

	SELFTEST_ASSERT(msg != NULL);
	if (!msg) {
		return;
	}
	root = cJSON_Parse(msg);
	free(msg);
	SELFTEST_ASSERT(root != NULL);
	if (!root) {
		return;
	}
	stats = cJSON_GetObjectItemCaseSensitive(root, "consumption_daily");
	SELFTEST_ASSERT(cJSON_IsArray(stats));
	SELFTEST_ASSERT(cJSON_GetArraySize(stats) == 4);
	for (i = 0; i < 4; i++) {
		cJSON *item = cJSON_GetArrayItem(stats, i);
		SELFTEST_ASSERT(cJSON_IsNumber(item) && (float)item->valuedouble == dailyStats[i]);
	}
	cJSON_Delete(root);
}


#endif
