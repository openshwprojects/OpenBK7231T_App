#if PLATFORM_RDA5981


#include "../hal_wifi.h"
#include "../hal_ota.h"
#include "../hal_flashConfig.h"
#include <easyflash.h>
#include "../../new_common.h"
#include "../../logging/logging.h"
#include "../../new_cfg.h"
#include "../../cmnds/cmd_public.h"
#include "rda59xx_daemon.h"
#include "maclib_task.h"
#include "rda59xx_lwip.h"
#include "rda5981_sys_data.h"
#include "lwip/dns.h"
#include "lwip/tcpip.h"
#include "lwip/priv/sockets_priv.h"
#include "FreeRTOS.h"
#include "task.h"
#include "timers.h"
static void (*g_wifiStatusCallback)(int code);
extern uint8_t macaddr[6];
extern struct netif lwip_sta_netif;
static char g_ipStr[16] = "unknown";
static char g_gwStr[16] = "unknown";
static char g_maskStr[16] = "unknown";
static char g_dnsStr[16] = "unknown";

const char* HAL_GetMyIPString()
{
	if (Main_IsOpenAccessPointMode())
		return "192.168.4.1";
	rda59xx_bss_info info = {0};
	rda59xx_sta_get_bss_info(&info);
	ip4_addr_t ip = {info.ipaddr}, mask = {info.mask}, gateway = {info.gateway}, dns = {info.dns1};
	ip4addr_ntoa_r(&ip, g_ipStr, sizeof(g_ipStr));
	ip4addr_ntoa_r(&mask, g_maskStr, sizeof(g_maskStr));
	ip4addr_ntoa_r(&gateway, g_gwStr, sizeof(g_gwStr));
	ip4addr_ntoa_r(&dns, g_dnsStr, sizeof(g_dnsStr));
	return g_ipStr;
}

const char* HAL_GetMyGatewayString()
{
	return Main_IsOpenAccessPointMode() ? "192.168.4.1" : g_gwStr;
}

const char* HAL_GetMyDNSString()
{
	return Main_IsOpenAccessPointMode() ? "0.0.0.0" : g_dnsStr;
}

const char* HAL_GetMyMaskString()
{
	return Main_IsOpenAccessPointMode() ? "255.255.255.0" : g_maskStr;
}

void WiFI_GetMacAddress(char* mac)
{
	memcpy(mac, macaddr, 6);
}

uint8_t HAL_GetWiFiChannel(uint8_t *chan)
{
	rda59xx_bss_info info = {0};
	rda59xx_sta_get_bss_info(&info);
	uint8_t value = Main_IsOpenAccessPointMode() ? 1 : info.channel;
	if (chan) *chan = value;
	return value;
}

char *HAL_GetWiFiBSSID(char *bssid)
{
	rda59xx_bss_info info = {0};
	rda59xx_sta_get_bss_info(&info);
	sprintf(bssid, MACSTR, MAC2STR(info.bssid));
	return bssid;
}

const char* HAL_GetMACStr(char* macstr)
{
	unsigned char mac[6];
	WiFI_GetMacAddress((char*)mac);
	sprintf(macstr, MACSTR, MAC2STR(mac));
	return macstr;
}

void HAL_PrintNetworkInfo()
{
	uint8_t mac[6];
	WiFI_GetMacAddress((char*)mac);
	ADDLOG_DEBUG(LOG_FEATURE_GENERAL, "+--------------- net device info ------------+\r\n");
	ADDLOG_DEBUG(LOG_FEATURE_GENERAL, "|netif type    : %-16s            |\r\n", Main_IsOpenAccessPointMode() == 0 ? "STA" : "AP");
	ADDLOG_DEBUG(LOG_FEATURE_GENERAL, "|netif rssi    = %-16i            |\r\n", HAL_GetWifiStrength());
	ADDLOG_DEBUG(LOG_FEATURE_GENERAL, "|netif ip      = %-16s            |\r\n", HAL_GetMyIPString());
	ADDLOG_DEBUG(LOG_FEATURE_GENERAL, "|netif mask    = %-16s            |\r\n", HAL_GetMyMaskString());
	ADDLOG_DEBUG(LOG_FEATURE_GENERAL, "|netif gateway = %-16s            |\r\n", HAL_GetMyGatewayString());
	ADDLOG_DEBUG(LOG_FEATURE_GENERAL, "|netif mac     : ["MACSTR"] %-6s  |\r\n", MAC2STR(mac), "");
	ADDLOG_DEBUG(LOG_FEATURE_GENERAL, "+--------------------------------------------+\r\n");
}

int HAL_GetWifiStrength()
{
	if (!(rda59xx_get_module_state() & STATE_STA))
		return 0;

	// Use the current AP reading, falling back to the association scan.
	rda59xx_scan_result ap = {0};
	int rssi = 0;
	if (rda59xx_get_joined_AP(&ap) == 0)
		rssi = ap.RSSI;
	if (!rssi) {
		rda59xx_bss_info info = {0};
		rda59xx_sta_get_bss_info(&info);
		rssi = info.rssi;
	}
	return rssi > 0 ? rssi - 128 : rssi;
}

void obk_wifi_cb(WIFI_EVENT evt, void* info)
{
	switch(evt)
	{
		case EVENT_AP_STARTED:
		case EVENT_AP_START_FAIL:
			g_powersave = false;
			if (g_wifiStatusCallback)
				g_wifiStatusCallback(evt == EVENT_AP_STARTED ? WIFI_AP_CONNECTED : WIFI_AP_FAILED);
			break;
		case EVENT_STA_POWER_SAVE:
			g_powersave = *(r_u8 *)info != 0;
			ADDLOG_INFO(LOG_FEATURE_GENERAL, "RDA STA power save %s", g_powersave ? "on" : "off");
			break;
		case EVENT_STA_DISCONNECTTED:
			g_powersave = false;
			if(g_wifiStatusCallback != NULL)
			{
				g_wifiStatusCallback(WIFI_STA_DISCONNECTED);
			}
			break;
		case EVENT_STA_CONNECT_FAIL:
			g_powersave = false;
			if(g_wifiStatusCallback != NULL)
			{
				g_wifiStatusCallback(WIFI_STA_AUTH_FAILED);
			}
			break;
		case EVENT_STA_LOST_IP:
			HAL_DisconnectFromWifi();
			break;
		case EVENT_STA_GOT_IP:
			HAL_GetMyIPString();
			if(g_wifiStatusCallback != NULL)
			{
				g_wifiStatusCallback(WIFI_STA_CONNECTED);
			}
		default:
			break;
	}
}
void HAL_WiFi_SetupStatusCallback(void (*cb)(int code))
{
	g_wifiStatusCallback = cb;
	rda59xx_wifi_set_event_cb(obk_wifi_cb);
}

// Scan, association and DHCP can outlast the main task's watchdog.
static bool connecting;
static rda59xx_sta_info station;
static ip_addr_t stationDNS;

static void connectTask(void *arg)
{
	// Set the persistent OBK device name before the daemon starts DHCP.
	LOCK_TCPIP_CORE();
	netif_set_hostname(&lwip_sta_netif, CFG_GetDeviceName());
	if (!station.dhcp)
		dns_setserver(0, &stationDNS);
	UNLOCK_TCPIP_CORE();
	int result = rda59xx_sta_connect(&station);
	taskENTER_CRITICAL();
	connecting = false;
	taskEXIT_CRITICAL();
	if (result && g_wifiStatusCallback)
		g_wifiStatusCallback(WIFI_STA_DISCONNECTED);
	vTaskDelete(NULL);
}

void HAL_ConnectToWiFi(const char* ssid, const char* key, obkStaticIP_t* ip)
{
	taskENTER_CRITICAL();
	bool busy = connecting;
	connecting = true;
	taskEXIT_CRITICAL();
	if(busy) return;
	if(g_wifiStatusCallback)
		g_wifiStatusCallback(WIFI_STA_CONNECTING);
	memset(&station, 0, sizeof(station));
	strncpy((char*)station.ssid, ssid, sizeof(station.ssid) - 1);
	if(key) strncpy((char*)station.pw, key, sizeof(station.pw) - 1);
	station.dhcp = !ip || !ip->localIPAddr[0];
	if(!station.dhcp)
	{
		memcpy(&station.ip, ip->localIPAddr, 4);
		memcpy(&station.netmask, ip->netMask, 4);
		memcpy(&station.gateway, ip->gatewayIPAddr, 4);
		memcpy(&stationDNS.addr, ip->dnsServerIpAddr, 4);
	}
	if(xTaskCreate(connectTask, "STA", 768, NULL, 14, NULL) != pdPASS)
	{
		taskENTER_CRITICAL();
		connecting = false;
		taskEXIT_CRITICAL();
		if(g_wifiStatusCallback)
			g_wifiStatusCallback(WIFI_STA_DISCONNECTED);
	}
}

void HAL_DisconnectFromWifi(void)
{
	rda59xx_request_disconnect();
}

int HAL_SetupWiFiOpenAccessPoint(const char* ssid)
{
	rda59xx_ap_info ap_info;
	memset((void*)&ap_info, 0, sizeof(ap_info));

	strncpy((char *)ap_info.ssid, ssid, sizeof(ap_info.ssid) - 1);

	ap_info.channel = 1;
	ap_info.hidden = false;
	ap_info.beacon = 0;

	ap_info.dhcps = inet_addr("192.168.4.100");
	ap_info.dhcpe = inet_addr("192.168.4.254");
	ap_info.ip = inet_addr("192.168.4.1");
	ap_info.gateway = inet_addr("192.168.4.1");
	ap_info.netmask = inet_addr("255.255.255.0");

	return rda59xx_request_ap(&ap_info);
}

static const char macKey[] = "RdaMac";

static bool validMac(const uint8_t* mac)
{
	return mac && !(mac[0] & 1) && memcmp(mac, (uint8_t[6]) { 0 }, 6);
}

// The caller holds the EasyFlash mutex across the lookup and value read.
// A failed metadata lookup can look like a missing key. Distinguish
// malformed values and failed value reads once we have the record.
static int readSavedMac(uint8_t* mac)
{
	struct env_node_obj node;
	if(!ef_get_env_obj(macKey, &node)) return 0;
	if(!node.crc_is_ok || node.status != ENV_WRITE || node.value_len != 6 ||
		ef_port_read(node.addr.value, (uint32_t*)mac, 6) != EF_NO_ERR ||
		!validMac(mac)) return -1;
	return 1;
}

static int saveMac(uint8_t* mac, bool generated)
{
	if(!validMac(mac)) return 0;
	int ok = 0;
	uint8_t saved[6] __attribute__((aligned(4)));
	int found = readSavedMac(saved);
	if(generated && found)
	{
		// A transient lookup failure must not replace a saved override.
		if(found > 0) memcpy(mac, saved, 6);
		ok = found > 0;
	}
	else if(found > 0 && !memcmp(saved, mac, 6))
	{
		ok = 1;
	}
	else
	{
		// Cleanup of the old record can fail after the new one commits.
		ef_set_env_blob(macKey, mac, 6);
		ok = readSavedMac(saved) > 0 && !memcmp(saved, mac, 6);
	}
	return ok;
}

void HAL_RDA5981_LoadMac(void)
{
	// entry_main has already supplied a factory or temporary local address.
	uint8_t saved[6] __attribute__((aligned(4)));
	int found = readSavedMac(saved);
	if(found > 0)
	{
		memcpy(macaddr, saved, 6);
	}
	else if(!found)
	{
		// The SDK caches successful factory reads. Retry an early I/O error
		// before deciding whether to persist a generated address.
		int status = rda5981_flash_read_mac_addr(saved);
		if(!status && validMac(saved))
			memcpy(macaddr, saved, 6);
		else if(status != RDA5981_SYS_DATA_READ_ERROR)
			saveMac(macaddr, true);
	}
}

int WiFI_SetMacAddress(char* mac)
{
	// Apply on next boot. Neither the driver nor the live lwIP interfaces
	// should report a different address partway through a connection.
	return saveMac((uint8_t*)mac, false);
}

#endif
