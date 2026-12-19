#ifdef WINDOWS
#include "../new_common.h"

#include "../cmnds/cmd_public.h"
#include "../hal/hal_wifi.h"
#include "../new_cfg.h"
#include "../httpserver/captive_dns.h"
#include "selftest_local.h"

#if ENABLE_WIFI_SETUP

void SIM_SetWiFiFailure(HALWifiFailure_t reason);
void SIM_SetWiFiScanStartFailures(int count);
void SIM_SetWiFiScanHiddenOnly(int hiddenOnly);
void Main_OnWiFiStatusChange(int code);

static void WiFiSetup_RunSeconds(int seconds) {
	int i;
	for (i = 0; i < seconds; i++) {
		Main_OnEverySecond();
	}
}

static void WiFiSetup_OpenAccessPoint(void) {
	CMD_ExecuteCommand("OpenAP", 0);
	WiFiSetup_RunSeconds(5);
	SELFTEST_ASSERT(Main_IsOpenAccessPointMode());
}

void Test_WiFiSetup(void) {
	char savedSSID[64];
	char savedPass[64];

	strcpy_safe(savedSSID, CFG_GetWiFiSSID(), sizeof(savedSSID));
	strcpy_safe(savedPass, CFG_GetWiFiPass(), sizeof(savedPass));
	CFG_SetWiFiSSID("");
	CFG_SetWiFiPass("");

	// A configured station never tries other networks;
	// setup starts from the open access point.
	Main_ConnectToWiFiNow();
	SELFTEST_ASSERT(!Main_IsOpenAccessPointMode());
	SELFTEST_ASSERT(CMD_ExecuteCommand("TryWiFi Home secret", 0) == CMD_RES_ERROR);

	WiFiSetup_OpenAccessPoint();
	SELFTEST_ASSERT(CMD_ExecuteCommand(
		"TryWiFi 0123456789012345678901234567890123456789012345678901234567890123 secret", 0) == CMD_RES_ERROR);
	SELFTEST_ASSERT(CMD_ExecuteCommand("TryWiFi 012345678901234567890123456789012 secret", 0) == CMD_RES_ERROR);
	SELFTEST_ASSERT(Main_GetWiFiSetupState() == WIFI_SETUP_IDLE);

	// A failed attempt reopens the access point,
	// keeps the name for the form and saves nothing.
	SIM_SetWiFiFailure(WIFI_FAILURE_WRONG_PASSWORD);
	SELFTEST_ASSERT(CMD_ExecuteCommand("TryWiFi \"Home Net\" wrong", 0) == CMD_RES_OK);
	SELFTEST_ASSERT(Main_GetWiFiSetupState() == WIFI_SETUP_TRYING);
	SELFTEST_ASSERT(CMD_ExecuteCommand("TryWiFi Other secret", 0) == CMD_RES_ERROR);
	WiFiSetup_RunSeconds(1);
	SELFTEST_ASSERT(Main_IsOpenAccessPointMode());
	WiFiSetup_RunSeconds(1);
	SELFTEST_ASSERT(!Main_IsOpenAccessPointMode());
	WiFiSetup_RunSeconds(29);
	SELFTEST_ASSERT(Main_GetWiFiSetupState() == WIFI_SETUP_TRYING);
	SELFTEST_ASSERT(!Main_IsOpenAccessPointMode());
	WiFiSetup_RunSeconds(1);
	SELFTEST_ASSERT(Main_GetWiFiSetupState() == WIFI_SETUP_WRONG_PASSWORD);
	SELFTEST_ASSERT(Main_IsOpenAccessPointMode());
	SELFTEST_ASSERT(!strcmp(Main_GetWiFiSetupSSID(), "Home Net"));
	SELFTEST_ASSERT(*CFG_GetWiFiSSID() == 0);
	SELFTEST_ASSERT(*CFG_GetWiFiPass() == 0);

	// Success saves the credentials and leaves the access point down.
	SIM_SetWiFiFailure(WIFI_FAILURE_NONE);
	SELFTEST_ASSERT(CMD_ExecuteCommand("TryWiFi \"Home Net\" right", 0) == CMD_RES_OK);
	WiFiSetup_RunSeconds(3);
	SELFTEST_ASSERT(Main_GetWiFiSetupState() == WIFI_SETUP_JOINED);
	SELFTEST_ASSERT(!Main_IsOpenAccessPointMode());
	SELFTEST_ASSERT(!strcmp(CFG_GetWiFiSSID(), "Home Net"));
	SELFTEST_ASSERT(!strcmp(CFG_GetWiFiPass(), "right"));
	WiFiSetup_RunSeconds(40);
	SELFTEST_ASSERT(!Main_IsOpenAccessPointMode());

	CFG_SetWiFiSSID(savedSSID);
	CFG_SetWiFiPass(savedPass);
}

static bool WiFiSetup_ReplyHasInOrder(const char *first, const char *second) {
	const char *a = strstr(Test_GetLastHTMLReply(), first);
	const char *b = strstr(Test_GetLastHTMLReply(), second);
	return a && b && a < b;
}

void Test_WiFiSetupPage(void) {
	char savedSSID[64], savedSSID2[64], savedPass[64], padding[1100], oversized[1200];

	strcpy_safe(savedSSID, CFG_GetWiFiSSID(), sizeof(savedSSID));
	strcpy_safe(savedSSID2, CFG_GetWiFiSSID2(), sizeof(savedSSID2));
	strcpy_safe(savedPass, CFG_GetWiFiPass(), sizeof(savedPass));
	CFG_SetWiFiSSID("");
	CFG_SetWiFiSSID2("");
	CFG_SetWiFiPass("");

	Test_FakeHTTPClientPacket_GET("wifisetup");
	SELFTEST_ASSERT_HTTP_RESPONSE_CONTAINS("Location: /index");
	Test_FakeHTTPClientPacket_POST("wifisetup", "ssid=Home+Net&other=&pass=rightpass");
	SELFTEST_ASSERT_HTTP_RESPONSE_CONTAINS("Location: /index");
	SELFTEST_ASSERT(!Test_LastHTTPRequestContains("rightpass"));
	Test_FakeHTTPClientPacket_GET_Host("generate_204", "connectivitycheck.gstatic.com");
	SELFTEST_ASSERT_HTTP_RESPONSE_NOT_CONTAINS("Location: http://");

	WiFiSetup_OpenAccessPoint();
	Test_FakeHTTPClientPacket_GET_Host("generate_204", "connectivitycheck.gstatic.com");
	SELFTEST_ASSERT_HTTP_RESPONSE_CONTAINS("302 Found");
	SELFTEST_ASSERT_HTTP_RESPONSE_CONTAINS("Location: http://127.0.0.1/wifisetup");
	Test_FakeHTTPClientPacket_GET_Host("index", "127.0.0.1:80");
	SELFTEST_ASSERT_HTTP_RESPONSE_NOT_CONTAINS("Location:");
	// Until a network is saved, the bare address opens the setup page.
	Test_FakeHTTPClientPacket_GET_Host("", "127.0.0.1");
	SELFTEST_ASSERT_HTTP_RESPONSE_CONTAINS("Location: /wifisetup");

	// Duplicates keep their strongest signal,
	// hidden networks are left out, and names are escaped.
	Test_FakeHTTPClientPacket_GET("wifisetup");
	SELFTEST_ASSERT(WiFiSetup_ReplyHasInOrder("Home Net (-50 dBm)", "Neighbour (-80 dBm)"));
	SELFTEST_ASSERT(WiFiSetup_ReplyHasInOrder("Neighbour (-80 dBm)", "&lt;b&gt;&amp;&quot;x' (-90 dBm)"));
	SELFTEST_ASSERT_HTML_REPLY_NOT_CONTAINS("(-70 dBm)");
	SELFTEST_ASSERT_HTML_REPLY_NOT_CONTAINS("(-60 dBm)");
	SELFTEST_ASSERT_HTML_REPLY_CONTAINS("<input type=\"password\" name=\"pass\"");
	SELFTEST_ASSERT_HTML_REPLY_CONTAINS("<input type=\"checkbox\" onchange=");
	SELFTEST_ASSERT_HTML_REPLY_CONTAINS("> Show password</label>");
	SELFTEST_ASSERT_HTML_REPLY_CONTAINS("<a href=\"http://127.0.0.1/wifisetup\" target=\"_blank\"");
	SELFTEST_ASSERT_HTML_REPLY_CONTAINS("rejoin this network to see why.</p><input type=\"submit\"");
	SELFTEST_ASSERT_HTML_REPLY_CONTAINS("about 35 s.<br>If it comes back");
	SELFTEST_ASSERT_HTML_REPLY_CONTAINS("<style>#main p{text-wrap:balance}</style>");
	// After the form, Android's check is answered
	// as online so the phone keeps the access point.
	Test_FakeHTTPClientPacket_GET_Host("generate_204", "connectivitycheck.gstatic.com");
	SELFTEST_ASSERT_HTTP_RESPONSE_CONTAINS("204 No Content");
	SELFTEST_ASSERT_HTTP_RESPONSE_NOT_CONTAINS("Location:");
	Test_FakeHTTPClientPacket_GET_Host("hotspot-detect.html", "captive.apple.com");
	SELFTEST_ASSERT_HTTP_RESPONSE_CONTAINS("Location: http://127.0.0.1/wifisetup");

	Test_FakeHTTPClientPacket_POST("wifisetup",
		"ssid=Home+Net&other=&pass=01234567890123456789012345678901234567890123456789012345678901234");
	SELFTEST_ASSERT_HTML_REPLY_CONTAINS("longer than its limit");
	Test_FakeHTTPClientPacket_POST("wifisetup", "ssid=&other=&pass=x");
	SELFTEST_ASSERT_HTML_REPLY_CONTAINS("Choose a network");
	Test_FakeHTTPClientPacket_POST("wifisetup", "ssid=Home+Net&other=&pass=short");
	SELFTEST_ASSERT_HTML_REPLY_CONTAINS("Wi-Fi passwords are 8 to 63 characters.");
	// A last field without '=' reads as empty,
	// not as the bytes after the body.
	Test_FakeHTTPClientPacket_POST("wifisetup", "pass=rightpass&ssid=&other");
	SELFTEST_ASSERT_HTML_REPLY_CONTAINS("Choose a network");
	SELFTEST_ASSERT(Main_GetWiFiSetupState() != WIFI_SETUP_TRYING);
	SELFTEST_ASSERT(!Test_LastHTTPRequestContains("rightpass"));
	// A body over the limit is refused unread, and still wiped from the receive buffer.
	memset(padding, 'x', sizeof(padding) - 1);
	padding[sizeof(padding) - 1] = 0;
	snprintf(oversized, sizeof(oversized), "ssid=Home+Net&other=&pass=rightpass&pad=%s", padding);
	Test_FakeHTTPClientPacket_POST("wifisetup", oversized);
	SELFTEST_ASSERT_HTML_REPLY_CONTAINS("did not arrive in full");
	SELFTEST_ASSERT(!Test_LastHTTPRequestContains("rightpass"));

	// With a web password, joining the open AP
	// is not enough to replace the network.
	CFG_SetWebPassword("secret");
	Test_FakeHTTPClientPacket_GET("wifisetup");
	SELFTEST_ASSERT_HTTP_RESPONSE_CONTAINS("401 Unauthorized");
	Test_FakeHTTPClientPacket_POST("wifisetup", "ssid=Home+Net&other=&pass=rightpass");
	SELFTEST_ASSERT_HTTP_RESPONSE_CONTAINS("401 Unauthorized");
	SELFTEST_ASSERT(Main_GetWiFiSetupState() != WIFI_SETUP_TRYING);
	CFG_SetWebPassword("");

	// A failure brings the form back with
	// the network chosen and no password in it.
	SIM_SetWiFiFailure(WIFI_FAILURE_WRONG_PASSWORD);
	// A name left in the hidden field does not
	// override the network chosen in the list.
	Test_FakeHTTPClientPacket_POST("wifisetup", "ssid=Home+Net&other=Leftover&pass=wrong%26pass");
	SELFTEST_ASSERT_HTML_REPLY_CONTAINS("Trying Home Net</h3>");
	SELFTEST_ASSERT(!strcmp(Main_GetWiFiSetupSSID(), "Home Net"));
	SELFTEST_ASSERT(Main_GetWiFiSetupState() == WIFI_SETUP_TRYING);
	WiFiSetup_RunSeconds(33);
	SELFTEST_ASSERT(Main_GetWiFiSetupState() == WIFI_SETUP_WRONG_PASSWORD);
	Test_FakeHTTPClientPacket_GET("wifisetup");
	SELFTEST_ASSERT_HTML_REPLY_CONTAINS("Home Net rejected the password");
	SELFTEST_ASSERT_HTML_REPLY_CONTAINS("<option selected value=\"Home Net\">");
	SELFTEST_ASSERT_HTML_REPLY_CONTAINS("<div id=\"other\" hidden>");
	SELFTEST_ASSERT_HTML_REPLY_NOT_CONTAINS("wrong&amp;pass");

	// "Other network" posts an empty selection and the typed name.
	SIM_SetWiFiFailure(WIFI_FAILURE_NONE);
	Test_FakeHTTPClientPacket_POST("wifisetup", "ssid=&other=Typed&pass=rightpass");
	SELFTEST_ASSERT(!strcmp(Main_GetWiFiSetupSSID(), "Typed"));
	WiFiSetup_RunSeconds(3);
	SELFTEST_ASSERT(Main_GetWiFiSetupState() == WIFI_SETUP_JOINED);
	SELFTEST_ASSERT(!strcmp(CFG_GetWiFiSSID(), "Typed"));
	Test_FakeHTTPClientPacket_GET("wifisetup");
	SELFTEST_ASSERT_HTTP_RESPONSE_CONTAINS("Location: /index");

	// With a saved network the main page stays,
	// even with the access point open.
	WiFiSetup_OpenAccessPoint();
	Test_FakeHTTPClientPacket_GET_Host("", "127.0.0.1");
	SELFTEST_ASSERT_HTTP_RESPONSE_CONTAINS("Location: /index");
	// Reconnecting to the saved network
	// would close the access point under the phone.
	Main_OnWiFiStatusChange(WIFI_STA_DISCONNECTED);
	WiFiSetup_RunSeconds(20);
	SELFTEST_ASSERT(Main_IsOpenAccessPointMode());
	// The second network alone counts as saved.
	CFG_SetWiFiSSID("");
	CFG_SetWiFiSSID2("Alternate");
	Test_FakeHTTPClientPacket_GET_Host("", "127.0.0.1");
	SELFTEST_ASSERT_HTTP_RESPONSE_CONTAINS("Location: /index");
	CFG_SetWiFiSSID2("");

	// A scan hearing only hidden networks leaves nothing to list.
	SIM_SetWiFiScanHiddenOnly(1);
	WiFiSetup_OpenAccessPoint();
	WiFiSetup_RunSeconds(1);
	Test_FakeHTTPClientPacket_GET("wifisetup");
	SELFTEST_ASSERT_HTML_REPLY_CONTAINS("No networks found.");
	SIM_SetWiFiScanHiddenOnly(0);
	// A scan that cannot start is retried
	// until the page stops waiting for it.
	SIM_SetWiFiScanStartFailures(1000);
	WiFiSetup_OpenAccessPoint();
	Test_FakeHTTPClientPacket_GET("wifisetup");
	SELFTEST_ASSERT_HTML_REPLY_CONTAINS("Still looking for networks");
	WiFiSetup_RunSeconds(20);
	Test_FakeHTTPClientPacket_GET("wifisetup");
	SELFTEST_ASSERT_HTML_REPLY_CONTAINS("No networks found.");
	SIM_SetWiFiScanStartFailures(2);
	WiFiSetup_OpenAccessPoint();
	WiFiSetup_RunSeconds(3);
	Test_FakeHTTPClientPacket_GET("wifisetup");
	SELFTEST_ASSERT_HTML_REPLY_CONTAINS("Home Net (-50 dBm)");
	SIM_SetWiFiScanStartFailures(0);
	Main_ConnectToWiFiNow();

	CFG_SetWiFiSSID(savedSSID);
	CFG_SetWiFiSSID2(savedSSID2);
	CFG_SetWiFiPass(savedPass);
}

void Test_CaptiveDNS(void) {
	static const byte ip[4] = { 192, 168, 4, 1 };
	// ID 0x1234, recursion desired,
	// one question: a.b, type A, class IN
	byte query[] = { 0x12, 0x34, 0x01, 0x00, 0, 1, 0, 0, 0, 0, 0, 0, 1, 'a', 1, 'b', 0, 0, 1, 0, 1 };
	byte reply[64];
	int len;

	len = CaptiveDNS_BuildReply(query, sizeof(query), reply, sizeof(reply), ip);
	SELFTEST_ASSERT(len == sizeof(query) + 16);
	SELFTEST_ASSERT(reply[0] == 0x12 && reply[1] == 0x34);
	SELFTEST_ASSERT(reply[2] == 0x81 && reply[3] == 0x80);
	SELFTEST_ASSERT(reply[7] == 1);
	SELFTEST_ASSERT(reply[sizeof(query)] == 0xC0 && reply[sizeof(query) + 1] == 12);
	SELFTEST_ASSERT(!memcmp(reply + len - 4, ip, 4));
	SELFTEST_ASSERT(CaptiveDNS_BuildReply(query, sizeof(query), reply, sizeof(query) + 15, ip) == 0);
	SELFTEST_ASSERT(CaptiveDNS_BuildReply(query, sizeof(query) - 1, reply, sizeof(reply), ip) == 0);

	// other types get no answer, so clients fall back to A
	query[18] = 28;
	len = CaptiveDNS_BuildReply(query, sizeof(query), reply, sizeof(reply), ip);
	SELFTEST_ASSERT(len == sizeof(query));
	SELFTEST_ASSERT(reply[7] == 0);
	query[18] = 1;

	query[5] = 2;
	SELFTEST_ASSERT(CaptiveDNS_BuildReply(query, sizeof(query), reply, sizeof(reply), ip) == 0);
	query[5] = 1;
	query[2] = 0x81;
	SELFTEST_ASSERT(CaptiveDNS_BuildReply(query, sizeof(query), reply, sizeof(reply), ip) == 0);
	query[2] = 0x01;
	query[12] = 0xC0;
	SELFTEST_ASSERT(CaptiveDNS_BuildReply(query, sizeof(query), reply, sizeof(reply), ip) == 0);
}

#endif
#endif
