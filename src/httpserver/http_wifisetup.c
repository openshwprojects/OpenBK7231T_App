#include "http_wifisetup.h"
#include "../hal/hal_wifi.h"
#include "../logging/logging.h"
#include "../new_cfg.h"

#if ENABLE_WIFI_SETUP

#if PLATFORM_BL602
#include "lwip/sockets.h"
#include <wifi_mgmr_ext.h>
#endif

#define SETUP_URL "/wifisetup"
#define SETUP_MAX_NETWORKS 16
#define SETUP_BODY_MAX 1024
#define SETUP_BODY_TIMEOUT_SECONDS 3

typedef struct {
	char ssid[33];
	int rssi;
} setupNetwork_t;

// strongest first
static setupNetwork_t g_networks[SETUP_MAX_NETWORKS];
static int g_numNetworks;
// a scan takes a few seconds, so past this
// the page stops waiting for one
#define SCAN_SECONDS 20
static int g_scanSecondsLeft;
static bool g_scanStarted;
static bool g_formServed;

static void WiFiSetupPage_AddNetwork(const char *ssid, int rssi, void *context) {
	bool *listCleared = context;
	int i, at;

	// the previous list stays on the page
	// until a scan returns something
	if (!*listCleared) {
		g_numNetworks = 0;
		*listCleared = true;
	}
	if (*ssid == 0 || strlen(ssid) >= sizeof(g_networks[0].ssid)) {
		return;
	}
	for (i = 0; i < g_numNetworks; i++) {
		if (!strcmp(g_networks[i].ssid, ssid)) {
			if (rssi <= g_networks[i].rssi) {
				return;
			}
			g_numNetworks--;
			memmove(&g_networks[i], &g_networks[i + 1], (g_numNetworks - i) * sizeof(g_networks[0]));
			break;
		}
	}
	for (at = 0; at < g_numNetworks && g_networks[at].rssi >= rssi; at++) {
	}
	if (at == SETUP_MAX_NETWORKS) {
		return;
	}
	if (g_numNetworks == SETUP_MAX_NETWORKS) {
		g_numNetworks--;
	}
	memmove(&g_networks[at + 1], &g_networks[at], (g_numNetworks - at) * sizeof(g_networks[0]));
	strcpy_safe(g_networks[at].ssid, ssid, sizeof(g_networks[at].ssid));
	g_networks[at].rssi = rssi;
	g_numNetworks++;
}

void WiFiSetupPage_OnAccessPointOpen(void) {
	g_scanSecondsLeft = SCAN_SECONDS;
	g_scanStarted = HAL_StartWiFiScan();
	g_formServed = false;
}

void WiFiSetupPage_RunEverySecond(void) {
	bool listCleared = false;

	if (g_scanSecondsLeft == 0) {
		return;
	}
	if (!g_scanStarted) {
		g_scanStarted = HAL_StartWiFiScan();
	} else if (HAL_ReadWiFiScan(WiFiSetupPage_AddNetwork, &listCleared)) {
		g_scanSecondsLeft = 0;
		ADDLOG_INFO(LOG_FEATURE_HTTP, "WiFi setup: %i networks to list", g_numNetworks);
		return;
	}
	if (--g_scanSecondsLeft == 0) {
		ADDLOG_ERROR(LOG_FEATURE_HTTP, "WiFi setup: no scan result after %i s", SCAN_SECONDS);
	}
}

static void WiFiSetupPage_Redirect(http_request_t *request, const char *location) {
	hprintf255(request, "HTTP/1.1 302 Found\r\nLocation: %s\r\nContent-Length: 0\r\nConnection: close\r\n\r\n",
			   location);
	poststr(request, NULL);
}

// Not HAL_GetMyIPString: it formats through inet_ntoa's
// static buffer, and each client has its own thread.
// false while the access point has no address yet
static bool WiFiSetupPage_GetIP(char *ip, int size) {
#if PLATFORM_BL602
	uint32_t address = 0, gw, mask;
	const byte *octets = (const byte *)&address;

	wifi_mgmr_ap_ip_get(&address, &gw, &mask);
	snprintf(ip, size, "%i.%i.%i.%i", octets[0], octets[1], octets[2], octets[3]);
	return address != 0;
#else
	strcpy_safe(ip, HAL_GetMyIPString(), size);
	return true;
#endif
}

bool WiFiSetupPage_RedirectCaptive(http_request_t *request) {
	char location[48], ip[16];
	const char *host = NULL;
	size_t ipLen;
	int i;

	if (!Main_IsOpenAccessPointMode()) {
		return false;
	}
	for (i = 0; i < request->numheaders; i++) {
		if (!my_strnicmp(request->headers[i], "Host:", 5)) {
			host = request->headers[i] + 5;
			while (*host == ' ') {
				host++;
			}
			break;
		}
	}
	// redirecting a request without
	// a Host header could loop forever
	if (host == NULL || !WiFiSetupPage_GetIP(ip, sizeof(ip))) {
		return false;
	}
	ipLen = strlen(ip);
	if (!strncmp(host, ip, ipLen) && (host[ipLen] == 0 || host[ipLen] == ':')) {
		return false;
	}
	// An Android phone left the access point 20 s after loading the form
	// while its connectivity checks were still redirected.
	if (g_formServed && (!strcmp(request->url, "generate_204") || !strcmp(request->url, "gen_204"))) {
		poststr(request, "HTTP/1.1 204 No Content\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
		poststr(request, NULL);
		return true;
	}
	snprintf(location, sizeof(location), "http://%s" SETUP_URL, ip);
	WiFiSetupPage_Redirect(request, location);
	return true;
}

bool WiFiSetupPage_RedirectUnconfigured(http_request_t *request) {
	if (!Main_IsOpenAccessPointMode() || CFG_HasWiFiNetwork()) {
		return false;
	}
	WiFiSetupPage_Redirect(request, SETUP_URL);
	return true;
}

static void WiFiSetupPage_PostStatus(http_request_t *request) {
	const char *ssid = Main_GetWiFiSetupSSID();

	switch (Main_GetWiFiSetupState()) {
	case WIFI_SETUP_TRYING:
		poststr(request, "<p>Trying ");
		poststr_escaped(request, (char *)ssid);
		poststr(request, "; the setup network goes down in a moment.</p>");
		break;
	case WIFI_SETUP_WRONG_PASSWORD:
		poststr(request, "<p class=\"error\">");
		poststr_escaped(request, (char *)ssid);
		poststr(request, " rejected the password.</p>");
		break;
	case WIFI_SETUP_NOT_FOUND:
	case WIFI_SETUP_NO_ANSWER:
		poststr(request, "<p class=\"error\">");
		poststr_escaped(request, (char *)ssid);
		poststr(request, " did not answer.<br>Check the name and that the device is in range.</p>");
		break;
	case WIFI_SETUP_FAILED:
		poststr(request, "<p class=\"error\">Joining ");
		poststr_escaped(request, (char *)ssid);
		hprintf255(request, " failed with code %i.</p>", HAL_GetWiFiFailureCode());
		break;
	default:
		break;
	}
}

static void WiFiSetupPage_PostTextInput(http_request_t *request, const char *label, const char *name, int maxLength,
										const char *value) {
	hprintf255(request, "<label>%s<br><input type=\"text\" name=\"%s\" maxlength=\"%i\" value=\"",
			   label, name, maxLength);
	poststr_escaped(request, (char *)value);
	poststr(request, "\"></label><br>");
}

static void WiFiSetupPage_PostForm(http_request_t *request, const char *error) {
	const char *previous = Main_GetWiFiSetupSSID();
	char ip[16];
	bool listed = false;
	bool other;
	int i;

	WiFiSetupPage_GetIP(ip, sizeof(ip));
	http_setup(request, httpMimeTypeHTML);
	http_html_start(request, "Wi-Fi setup");
	// on a phone, a sentence otherwise wraps wherever the width
	// runs out, often leaving one word on its last line
	poststr(request, "<style>#main p{text-wrap:balance}</style><h3>Wi-Fi setup</h3>");
	if (error) {
		hprintf255(request, "<p class=\"error\">%s</p>", error);
	} else {
		WiFiSetupPage_PostStatus(request);
	}
	if (g_numNetworks == 0) {
		poststr(request, g_scanSecondsLeft ? "<p>Still looking for networks; reload in a few seconds.</p>"
										   : "<p>No networks found. Type the network name below.</p>");
	}
	poststr(request, "<form method=\"post\" action=\"" SETUP_URL "\"><label>Network<br><select name=\"ssid\" "
					 "onchange=\"document.getElementById('other').hidden=this.value!=''\">");
	for (i = 0; i < g_numNetworks; i++) {
		bool selected = !strcmp(g_networks[i].ssid, previous);
		listed |= selected;
		hprintf255(request, "<option%s value=\"", selected ? " selected" : "");
		poststr_escaped(request, g_networks[i].ssid);
		poststr(request, "\">");
		poststr_escaped(request, g_networks[i].ssid);
		hprintf255(request, " (%i dBm)</option>", g_networks[i].rssi);
	}
	other = g_numNetworks == 0 || (*previous && !listed);
	hprintf255(request, "<option value=\"\"%s>Other network&hellip;</option></select></label><br><div id=\"other\"%s>",
			   other ? " selected" : "", other ? "" : " hidden");
	WiFiSetupPage_PostTextInput(request, "Network name", "other", 32, listed ? "" : previous);
	poststr(request, "</div>");
	poststr(request, "<label>Password<br><input type=\"password\" name=\"pass\" id=\"pass\" minlength=\"8\" maxlength=\"63\"></label><br>"
					 "<label style=\"display:inline-block;margin-bottom:1em\"><input type=\"checkbox\" "
					 "onchange=\"document.getElementById('pass').type=this.checked?'text':'password'\"> Show password</label><br>");
	poststr(request, "<p>On Connect, this network goes away for about 35 s.<br>"
					 "If it comes back, the device could not join: rejoin this network to see why.</p>"
					 "<input type=\"submit\" value=\"Connect\"></form>");
	hprintf255(request, "<p>If this page closes, open <a href=\"http://%s" SETUP_URL "\" target=\"_blank\" "
						"rel=\"noopener\">http://%s" SETUP_URL "</a> in a browser.</p>",
			   ip, ip);
	poststr(request, "<p><a href=\"/index\">Device settings</a></p>");
	// not http_html_end: its script and build footer would make up a third of the page
	poststr(request, htmlBodyEnd);
	poststr(request, NULL);
}

// Main_TryWiFi only accepts an attempt from the open access point.
static bool WiFiSetupPage_RedirectUnlessOpen(http_request_t *request) {
	if (Main_IsOpenAccessPointMode()) {
		return false;
	}
	WiFiSetupPage_Redirect(request, "/index");
	return true;
}

static int WiFiSetupPage_Get(http_request_t *request) {
	if (!WiFiSetupPage_RedirectUnlessOpen(request)) {
		WiFiSetupPage_PostForm(request, NULL);
		g_formServed = true;
	}
	return 0;
}

// volatile, so the compiler keeps the stores into buffers
// that are freed or go out of scope next
static void WiFiSetupPage_Wipe(void *data, int size) {
	volatile char *p = data;

	while (size-- > 0) {
		*p++ = 0;
	}
}

// the server frees its receive buffer without clearing it
static void WiFiSetupPage_WipeRequestBody(http_request_t *request) {
	if (request->bodystart) {
		WiFiSetupPage_Wipe(request->bodystart, (int)(request->received + request->receivedLen - request->bodystart));
	}
}

// BL602's server makes a single recv, so a body in a later TCP segment is read here.
// Returns NULL for a body that is too long or did not arrive in full.
static char *WiFiSetupPage_ReadBody(http_request_t *request, int *length) {
	int have = request->bodystart ? request->bodylen : 0;
	int want = request->contentLength < 0 ? have : request->contentLength;
	char *body;

	if (want > SETUP_BODY_MAX || have > want) {
		return NULL;
	}
	body = os_malloc(want + 1);
	if (body == NULL) {
		return NULL;
	}
	if (have > 0) {
		memcpy(body, request->bodystart, have);
	}
#if PLATFORM_BL602
	if (have < want) {
		struct timeval timeout = {.tv_sec = SETUP_BODY_TIMEOUT_SECONDS};
		setsockopt(request->fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
		while (have < want) {
			int got = recv(request->fd, body + have, want - have, 0);
			if (got <= 0) {
				break;
			}
			have += got;
		}
	}
#endif
	if (have < want) {
		WiFiSetupPage_Wipe(body, have);
		os_free(body);
		return NULL;
	}
	body[have] = 0;
	*length = have;
	return body;
}

// false when the decoded value does not fit,
// which http_getRawArg would silently truncate
static bool WiFiSetupPage_GetField(const char *body, const char *name, char *value, int size) {
	return http_getRawArg(body, name, value, size) < size;
}

static int WiFiSetupPage_Post(http_request_t *request) {
	char ssid[64], other[64], pass[64];
	const char *error = NULL;
	const char *network;
	char *body;
	int length;

	if (WiFiSetupPage_RedirectUnlessOpen(request)) {
		WiFiSetupPage_WipeRequestBody(request);
		return 0;
	}
	body = WiFiSetupPage_ReadBody(request, &length);
	if (body == NULL) {
		WiFiSetupPage_WipeRequestBody(request);
		WiFiSetupPage_PostForm(request, "The form did not arrive in full; send it again.");
		return 0;
	}
	if (!WiFiSetupPage_GetField(body, "ssid", ssid, sizeof(ssid)) || !WiFiSetupPage_GetField(body, "other", other, sizeof(other)) || !WiFiSetupPage_GetField(body, "pass", pass, sizeof(pass))) {
		error = "A field is longer than its limit.";
	}
	WiFiSetupPage_Wipe(body, length);
	os_free(body);
	WiFiSetupPage_WipeRequestBody(request);

	// "Other network" posts an empty selection;
	// only then does the typed name count
	network = *ssid ? ssid : other;
	if (error == NULL && (*network == 0 || strlen(network) > 32)) {
		error = "Choose a network, or type a name of 1-32 characters.";
	}
	// WPA's minimum length; an empty password means an open network
	if (error == NULL && *pass && strlen(pass) < 8) {
		error = "Wi-Fi passwords are 8 to 63 characters.";
	}
	if (error == NULL && !Main_TryWiFi(network, pass)) {
		error = "An attempt is already under way.";
	}
	WiFiSetupPage_Wipe(pass, sizeof(pass));
	if (error) {
		WiFiSetupPage_PostForm(request, error);
		return 0;
	}

	http_setup(request, httpMimeTypeHTML);
	http_html_start(request, "Wi-Fi setup");
	poststr(request, "<h3>Trying ");
	poststr_escaped(request, (char *)network);
	poststr(request, "</h3>");
	poststr(request, htmlBodyEnd);
	poststr(request, NULL);
	return 0;
}

void WiFiSetupPage_Init(void) {
	HTTP_RegisterCallback(SETUP_URL, HTTP_GET, WiFiSetupPage_Get, 1);
	HTTP_RegisterCallback(SETUP_URL, HTTP_POST, WiFiSetupPage_Post, 1);
}

#endif
