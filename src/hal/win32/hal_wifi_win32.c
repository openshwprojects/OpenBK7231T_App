#ifdef WINDOWS

#include "../hal_wifi.h"
#include "../../new_cfg.h"
#include "../../new_pins.h"


#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>
#include <stdarg.h>


static void (*g_wifiStatusCallback)(int code);

static char g_ipStr[32];

static HALWifiFailure_t g_simFailure = WIFI_FAILURE_NONE;
static HALWifiFailure_t g_lastFailure = WIFI_FAILURE_NONE;

// selftests: make connection attempts fail
// with this reason until set back to WIFI_FAILURE_NONE
void SIM_SetWiFiFailure(HALWifiFailure_t reason) {
	g_simFailure = reason;
}

void HAL_ConnectToWiFi(const char *ssid, const char *psk, obkStaticIP_t *ip)
{
	g_lastFailure = g_simFailure;
	if (g_wifiStatusCallback) {
		g_wifiStatusCallback(g_simFailure == WIFI_FAILURE_NONE ? WIFI_STA_CONNECTED : WIFI_STA_DISCONNECTED);
	}
	else {
		printf("Win32 simulator - not calling g_wifiStatusCallback because it's null\n");
	}
}

void HAL_FastConnectToWiFi(const char* oob_ssid, const char* connect_key, obkStaticIP_t* ip)
{
	HAL_ConnectToWiFi(oob_ssid, connect_key, ip);
}

void HAL_DisableEnhancedFastConnect()
{

}

void HAL_DisconnectFromWifi()
{

}

int HAL_SetupWiFiOpenAccessPoint(const char *ssid) {


	return 0;
}

void HAL_StopWiFiOpenAccessPoint(void) {
}

void HAL_StopWiFiStation(void) {
}

HALWifiFailure_t HAL_GetWiFiFailureReason(void) {
	return g_lastFailure;
}

int HAL_GetWiFiFailureCode(void) {
	return g_lastFailure;
}

static int g_simScanStartFailures;
static int g_simScanHiddenOnly;
static int g_simScanStarted;

// selftests: make the next scan starts fail
void SIM_SetWiFiScanStartFailures(int count) {
	g_simScanStartFailures = count;
}

// selftests: make scans hear only a hidden network
void SIM_SetWiFiScanHiddenOnly(int hiddenOnly) {
	g_simScanHiddenOnly = hiddenOnly;
}

int HAL_StartWiFiScan(void) {
	if (g_simScanStartFailures > 0) {
		g_simScanStartFailures--;
		return 0;
	}
	g_simScanStarted = 1;
	return 1;
}

int HAL_ReadWiFiScan(void (*found)(const char *ssid, int rssi, void *context), void *context) {
	if (!g_simScanStarted) {
		return 0;
	}
	g_simScanStarted = 0;
	if (g_simScanHiddenOnly) {
		found("", -60, context);
		return 1;
	}
	// a repeated name, a hidden network and markup
	// that must be escaped, as a real scan can return
	found("Neighbour", -80, context);
	found("Home Net", -70, context);
	found("", -60, context);
	found("Home Net", -50, context);
	found("<b>&\"x'", -90, context);
	return 1;
}

void HAL_WiFi_SetupStatusCallback(void (*cb)(int code)) {
	g_wifiStatusCallback = cb;
	// ok
	return;
}

int WiFI_SetMacAddress(char *mac) {
	// will be done after restarting
//	wlan_set_mac_addr(mac, 6);

	return 1;

}
void WiFI_GetMacAddress(char *mac) {
#ifndef LINUX
	mac[0] = 0xBA;
	mac[1] = 0xDA;
	mac[2] = 0x31;
	mac[3] = 0x45;
	mac[4] = 0xCA;
	mac[5] = 0xFF;
#else
	mac[0] = 0xCA;
	mac[1] = 0xFF;
	mac[2] = 0xEE;
	mac[3] = 0xCA;
	mac[4] = 0xFF;
	mac[5] = 0xEE;
#endif
}

void HAL_PrintNetworkInfo() {

}
int HAL_GetWifiStrength() {
    return -1;
}
char* HAL_GetWiFiBSSID(char* bssid) {
	strcpy(bssid, "30:B5:C2:5D:70:72");
	return bssid;
};
uint8_t HAL_GetWiFiChannel(uint8_t *chan) {
	*chan = 0;
	return *chan;
};
const char *HAL_GetMyIPString() {
	strcpy(g_ipStr,"127.0.0.1");
	return g_ipStr;
}
const char* HAL_GetMyGatewayString() {
	return "192.168.0.1";
}
const char* HAL_GetMyDNSString() {
	return "192.168.0.1";
}
const char* HAL_GetMyMaskString() {
	return "255.255.255.0";
}

const char *HAL_GetMACStr(char *macstr) {
	unsigned char mac[32]= { 0 };
//	WiFI_GetMacAddress((char *)mac);
	sprintf(macstr,"%02X%02X%02X%02X%02X%02X",mac[0],mac[1],mac[2],mac[3],mac[4],mac[5]);
	return macstr;
}

#endif // WINDOWS
