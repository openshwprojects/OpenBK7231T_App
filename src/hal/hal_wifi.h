#ifndef __HAL_WIFI_H__
#define __HAL_WIFI_H__

#ifndef MAC2STR
#define MAC2STR(a) (a)[0], (a)[1], (a)[2], (a)[3], (a)[4], (a)[5]
#endif
#ifndef MACSTR
#define MACSTR "%02x:%02x:%02x:%02x:%02x:%02x"
#endif

typedef enum HALWifiStatus {
	WIFI_UNDEFINED,
	WIFI_STA_CONNECTING,
	WIFI_STA_DISCONNECTED,
	WIFI_STA_AUTH_FAILED,
	WIFI_STA_CONNECTED,
	WIFI_AP_CONNECTED,
	WIFI_AP_FAILED,
} HALWifiStatus_t;

// why the last station connection attempt failed,
// as far as the platform can tell
typedef enum HALWifiFailure {
	WIFI_FAILURE_NONE,
	WIFI_FAILURE_WRONG_PASSWORD,
	WIFI_FAILURE_NOT_FOUND,
	WIFI_FAILURE_OTHER,
} HALWifiFailure_t;

typedef struct obkStaticIP_s {
	unsigned char localIPAddr[4];
	unsigned char netMask[4];
	unsigned char gatewayIPAddr[4];
	unsigned char dnsServerIpAddr[4];
} obkStaticIP_t;

typedef struct
{
	char bssid[6];
	unsigned int channel;
	unsigned int security_type;
#if PLATFORM_REALTEK
	unsigned char wpa_global_PSK[40];
	char pwd[128 + 1];
#elif PLATFORM_LN882H
	unsigned char psk[40];
#else
	char psk[64];
#endif
#if PLATFORM_BL602 || PLATFORM_BL616
	char pwd[64 + 1];
#endif
} obkFastConnectData_t;

int HAL_SetupWiFiOpenAccessPoint(const char* ssid);
void HAL_ConnectToWiFi(const char* oob_ssid, const char* connect_key, obkStaticIP_t *ip);
void HAL_FastConnectToWiFi(const char* oob_ssid, const char* connect_key, obkStaticIP_t* ip);
void HAL_DisableEnhancedFastConnect();
void HAL_DisconnectFromWifi();
void HAL_WiFi_SetupStatusCallback(void (*cb)(int code));
// Implemented by platforms that enable ENABLE_WIFI_SETUP.
void HAL_StopWiFiOpenAccessPoint(void);
// disconnects and keeps the station from reconnecting
// until the next HAL_ConnectToWiFi
void HAL_StopWiFiStation(void);
HALWifiFailure_t HAL_GetWiFiFailureReason(void);
// the platform's own code behind the reason, for logs
int HAL_GetWiFiFailureCode(void);
// 0 if the scan could not start
int HAL_StartWiFiScan(void);
// 0 until the scan has finished; then calls found once
// per access point heard, in no particular order, and returns 1.
int HAL_ReadWiFiScan(void (*found)(const char *ssid, int rssi, void *context), void *context);
// This must return correct IP for both SOFT_AP and STATION modes,
// because, for example, javascript control panel requires it
const char* HAL_GetMyIPString();
const char* HAL_GetMyGatewayString();
const char* HAL_GetMyDNSString();
const char* HAL_GetMyMaskString();
const char* HAL_GetMACStr(char* macstr);

// Get WiFi Information (SSID / BSSID) - e.g. to display on status page 
// ATM there is only one SSID, so need for this code
//char* HAL_GetWiFiSSID(char* ssid);

char* HAL_GetWiFiBSSID(char* bssid);
typedef unsigned char uint8_t ;
uint8_t HAL_GetWiFiChannel(uint8_t *chan);

void WiFI_GetMacAddress(char* mac);
int WiFI_SetMacAddress(char* mac);
void HAL_PrintNetworkInfo();
int HAL_GetWifiStrength();

#endif
