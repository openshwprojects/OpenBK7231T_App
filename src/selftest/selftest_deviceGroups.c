#ifdef WINDOWS

#include "selftest_local.h"
#include "../driver/drv_local.h"
#include "../devicegroups/deviceGroups_local.h"
#include "../bitmessage/bitmessage_public.h"

static int sim_fakeSeq = 1;

void SIM_SendFakeDGRPowerPacketToSelf(const char *groupName, int seq, int powerBits, int powerCount) {
	byte buffer[256];
	int len;

	len = DGR_Quick_FormatPowerState(buffer, sizeof(buffer), groupName, seq, 0, powerBits, powerCount);

	DGR_SpoofNextDGRPacketSource("192.168.0.123");
	DGR_ProcessIncomingPacket((char*)buffer, len);
}

void SIM_SendFakeDGRBrightnessPacketToSelf(const char *groupName, int seq, byte brightness) {
	byte buffer[256];
	int len;

	len = DGR_Quick_FormatBrightness(buffer, sizeof(buffer), groupName, seq, 0, brightness);

	DGR_SpoofNextDGRPacketSource("192.168.0.123");
	DGR_ProcessIncomingPacket((char*)buffer, len);
}

void SIM_SendFakeDGRBrightnessPacketToSelf_Next(const char *groupName, byte brightness) {

	sim_fakeSeq++;

	SIM_SendFakeDGRBrightnessPacketToSelf(groupName, sim_fakeSeq,  brightness);
}

void SIM_SendFakeDGRPowerPacketToSelf_Next(const char *groupName, int powerBits, int powerCount) {
	
	sim_fakeSeq++;

	SIM_SendFakeDGRPowerPacketToSelf(groupName, sim_fakeSeq, powerBits, powerCount);
}

static void Test_DeviceGroups_StringBounds(void) {
	bitMessage_t msg;
	byte name[] = { 'r', 'o', 'o', 'm', 0, 42 };
	char out[5];
	byte longName[33];
	char groupName[32];

	MSG_BeginReading(&msg, name, sizeof(name));
	SELFTEST_ASSERT(MSG_ReadString(&msg, out, sizeof(out)) == 4);
	SELFTEST_ASSERT(!strcmp(out, "room"));
	SELFTEST_ASSERT(MSG_ReadByte(&msg) == 42);

	MSG_BeginReading(&msg, name, sizeof(name));
	SELFTEST_ASSERT(MSG_ReadString(&msg, out, sizeof(out) - 1) == -1);
	SELFTEST_ASSERT(msg.position == 0 && out[0] == 0);

	MSG_BeginReading(&msg, name, 4);
	SELFTEST_ASSERT(MSG_ReadString(&msg, out, sizeof(out)) == -1);
	SELFTEST_ASSERT(msg.position == 0 && out[0] == 0);

	memset(longName, 'a', sizeof(longName));
	longName[31] = 0;
	MSG_BeginReading(&msg, longName, 32);
	SELFTEST_ASSERT(MSG_ReadString(&msg, groupName, sizeof(groupName)) == 31);
	SELFTEST_ASSERT(groupName[31] == 0);
	longName[31] = 'a';
	longName[32] = 0;
	MSG_BeginReading(&msg, longName, sizeof(longName));
	SELFTEST_ASSERT(MSG_ReadString(&msg, groupName, sizeof(groupName)) == -1);
	SELFTEST_ASSERT(msg.position == 0 && groupName[0] == 0);
}

static void Test_DeviceGroups_FullPacket(const char *groupName) {
	byte packet[MAX_DGR_PACKET + 1];
	int len = DGR_Quick_FormatPowerState(packet, MAX_DGR_PACKET, groupName, ++sim_fakeSeq, 0, 2, 2);
	// Insert a length-prefixed command before the five-byte power item and EOL.
	int offset = len - 6;
	int commandLen = MAX_DGR_PACKET - len - 2;
	memmove(packet + MAX_DGR_PACKET - 6, packet + offset, 6);
	packet[offset] = DGR_ITEM_COMMAND;
	packet[offset + 1] = (byte)commandLen;
	memset(packet + offset + 2, 'x', commandLen);
	packet[MAX_DGR_PACKET - 7] = 0;
	packet[MAX_DGR_PACKET] = 42;

	DGR_SpoofNextDGRPacketSource("192.168.0.123");
	DGR_ProcessIncomingPacket((char*)packet, MAX_DGR_PACKET + 1);
	SELFTEST_ASSERT_CHANNEL(2, 0);
	DGR_ProcessIncomingPacket((char*)packet, MAX_DGR_PACKET);
	SELFTEST_ASSERT_CHANNEL(2, 1);
	SELFTEST_ASSERT(packet[MAX_DGR_PACKET] == 42);
}

void Test_DeviceGroups_TwoRelays() {
	const char *testName = "win_dblR3l4yTst";
	// reset whole device
	SIM_ClearOBK(0);
	PIN_SetPinRoleForPinIndex(9, IOR_Relay);
	PIN_SetPinChannelForPinIndex(9, 1);

	PIN_SetPinRoleForPinIndex(10, IOR_Relay);
	PIN_SetPinChannelForPinIndex(10, 2);

	CMD_ExecuteCommand("setChannel 1 0", 0);
	CMD_ExecuteCommand("setChannel 2 0", 0);

	SELFTEST_ASSERT_CHANNEL(1, 0);
	SELFTEST_ASSERT_CHANNEL(2, 0);

	CFG_DeviceGroups_SetName(testName);
	CFG_DeviceGroups_SetRecvFlags(0);
	CFG_DeviceGroups_SetSendFlags(0);
	CMD_ExecuteCommand("startDriver DGR", 0);

	// wrong dgr name
	SIM_SendFakeDGRPowerPacketToSelf_Next("test_smOth3rGrps", 0b10, 2);
	SELFTEST_ASSERT_CHANNEL(1, 0);
	SELFTEST_ASSERT_CHANNEL(2, 0);
	// not enabled in flags
	SIM_SendFakeDGRPowerPacketToSelf_Next(testName, 0b10, 2);
	SELFTEST_ASSERT_CHANNEL(1, 0);
	SELFTEST_ASSERT_CHANNEL(2, 0);

	CFG_DeviceGroups_SetRecvFlags(DGR_SHARE_POWER);
	CFG_DeviceGroups_SetSendFlags(0);

	// should work
	SIM_SendFakeDGRPowerPacketToSelf_Next(testName, 0b10, 2);
	SELFTEST_ASSERT_CHANNEL(1, 0);
	SELFTEST_ASSERT_CHANNEL(2, 1);

	// should work
	SIM_SendFakeDGRPowerPacketToSelf_Next(testName, 0b11, 2);
	SELFTEST_ASSERT_CHANNEL(1, 1);
	SELFTEST_ASSERT_CHANNEL(2, 1);

	// should work
	SIM_SendFakeDGRPowerPacketToSelf_Next(testName, 0b01, 2);
	SELFTEST_ASSERT_CHANNEL(1, 1);
	SELFTEST_ASSERT_CHANNEL(2, 0);
	// Exercise the full receive capacity as well as the normal short packets.
	Test_DeviceGroups_FullPacket(testName);
}

void Test_DeviceGroups_RGB() {
	const char *testName = "win_RGByTst";
	SIM_ClearOBK(0);
	PIN_SetPinRoleForPinIndex(24, IOR_PWM);
	PIN_SetPinChannelForPinIndex(24, 1);

	PIN_SetPinRoleForPinIndex(26, IOR_PWM);
	PIN_SetPinChannelForPinIndex(26, 2);

	PIN_SetPinRoleForPinIndex(9, IOR_PWM);
	PIN_SetPinChannelForPinIndex(9, 3);

	CFG_DeviceGroups_SetName(testName);
	CFG_DeviceGroups_SetRecvFlags(0);
	CFG_DeviceGroups_SetSendFlags(0);
	CMD_ExecuteCommand("startDriver DGR", 0);


	CMD_ExecuteCommand("led_enableAll 1", 0);
	CMD_ExecuteCommand("led_dimmer 100", 0);
	CMD_ExecuteCommand("led_basecolor_rgb FF0000", 0);

	SELFTEST_ASSERT_CHANNEL(1, 100);
	SELFTEST_ASSERT_CHANNEL(2, 0);
	SELFTEST_ASSERT_CHANNEL(3, 0);

	SIM_SendFakeDGRPowerPacketToSelf_Next("test_smOth3rGrps", 0b0, 1);

	SELFTEST_ASSERT_CHANNEL(1, 100);
	SELFTEST_ASSERT_CHANNEL(2, 0);
	SELFTEST_ASSERT_CHANNEL(3, 0);

	SIM_SendFakeDGRPowerPacketToSelf_Next(testName, 0b0, 1);

	SELFTEST_ASSERT_CHANNEL(1, 100);
	SELFTEST_ASSERT_CHANNEL(2, 0);
	SELFTEST_ASSERT_CHANNEL(3, 0);

	CFG_DeviceGroups_SetRecvFlags(DGR_SHARE_POWER);
	CFG_DeviceGroups_SetSendFlags(0);

	SIM_SendFakeDGRPowerPacketToSelf_Next(testName, 0b0, 1);

	SELFTEST_ASSERT_CHANNEL(1, 0);
	SELFTEST_ASSERT_CHANNEL(2, 0);
	SELFTEST_ASSERT_CHANNEL(3, 0);

	SIM_SendFakeDGRPowerPacketToSelf_Next(testName, 0b1, 1);

	SELFTEST_ASSERT_CHANNEL(1, 100);
	SELFTEST_ASSERT_CHANNEL(2, 0);
	SELFTEST_ASSERT_CHANNEL(3, 0);

	SIM_SendFakeDGRBrightnessPacketToSelf_Next(testName, 127);

	SELFTEST_ASSERT_CHANNEL(1, 100);
	SELFTEST_ASSERT_CHANNEL(2, 0);
	SELFTEST_ASSERT_CHANNEL(3, 0);

	CFG_DeviceGroups_SetRecvFlags(DGR_SHARE_POWER | DGR_SHARE_LIGHT_BRI);
	CFG_DeviceGroups_SetSendFlags(0);

	SIM_SendFakeDGRBrightnessPacketToSelf_Next(testName, 127);

	printf("R %i G %i B %i\n", CHANNEL_Get(1), CHANNEL_Get(2), CHANNEL_Get(3));

	SELFTEST_ASSERT_CHANNEL(1, 20);
	SELFTEST_ASSERT_CHANNEL(2, 0);
	SELFTEST_ASSERT_CHANNEL(3, 0);

	SIM_SendFakeDGRBrightnessPacketToSelf_Next(testName, 255);

	printf("R %i G %i B %i\n", CHANNEL_Get(1), CHANNEL_Get(2), CHANNEL_Get(3));

	SELFTEST_ASSERT_CHANNEL(1, 100);
	SELFTEST_ASSERT_CHANNEL(2, 0);
	SELFTEST_ASSERT_CHANNEL(3, 0);

}
void Test_DeviceGroups() {
	Test_DeviceGroups_StringBounds();

	Test_DeviceGroups_TwoRelays();
	Test_DeviceGroups_RGB();

}


#endif
