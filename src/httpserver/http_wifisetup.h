#ifndef __HTTP_WIFISETUP_H__
#define __HTTP_WIFISETUP_H__

#include "../new_common.h"
#include "new_http.h"

#if ENABLE_WIFI_SETUP
void WiFiSetupPage_Init(void);
// starts the scan the page lists and the DNS that leads phones to the page
void WiFiSetupPage_OnAccessPointOpen(void);
void WiFiSetupPage_RunEverySecond(void);
// While the setup access point is open, answers requests
// for any other host with a redirect to the setup page.
// Once the page has loaded, Android's connectivity checks get the "online" reply instead.
bool WiFiSetupPage_RedirectCaptive(http_request_t *request);
// Sends the root URL to the setup page instead of the main page until a network is saved.
// A module with a saved network keeps its main page, even with the access point open.
bool WiFiSetupPage_RedirectUnconfigured(http_request_t *request);
#endif

#endif
