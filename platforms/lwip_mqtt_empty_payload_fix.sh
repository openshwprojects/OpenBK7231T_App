#!/bin/sh
# Backport of lwIP commit eea95459 ("mqtt: add more length validity checks in
# mqtt_message_received", lwIP >= 2.1.0) to the lwIP 2.0.x MQTT client.
#
# lwIP 2.0.x checks that the topic plus one byte for the zero terminator fits in the
# *message* length. A QoS 0 PUBLISH with an empty payload has exactly the topic length,
# so the client drops the MQTT connection (e.g. when a retained message is cleared, or
# for a Tasmota-style "cmnd/<topic>/power" query without payload).
# The fix checks the topic (and packet id for QoS > 0) against the message length, and
# the terminator byte against the receive buffer. The SDK stays on lwIP 2.0.x.
#
# Usage (from the repository root, in platforms/<platform>/pre_build.sh):
#   sh platforms/lwip_mqtt_empty_payload_fix.sh <path to the compiled mqtt.c>
# Idempotent. Only prints a warning if the file or the expected code is not found.

FILE="$1"
OLD='      if ((after_topic + (qos? 2 : 1)) > length) {'
MARK='Backport of lwIP commit eea95459'

if [ ! -f "$FILE" ]; then
	echo "PREBUILD: WARN lwIP MQTT empty payload fix: file not found: $FILE"
	exit 0
fi
if grep -qF "$MARK" "$FILE"; then
	echo "PREBUILD: lwIP MQTT empty payload fix already applied: $FILE"
	exit 0
fi
if [ "$(grep -cF "$OLD" "$FILE")" != "1" ]; then
	echo "PREBUILD: WARN lwIP MQTT empty payload fix: expected check not found, not applied: $FILE"
	exit 0
fi

TMP="$FILE.obk_tmp"
awk -v old="$OLD" '
$0 == "      /* Check length, add one byte even for QoS 0 so that zero termination will fit */" { held = $0; next }
held != "" && $0 != old { print held; held = "" }
$0 == old {
	held = ""
	print "      /* Backport of lwIP commit eea95459 (lwIP >= 2.1.0): the message must hold"
	print "         the topic (and packet id for QoS > 0); the extra byte for the zero"
	print "         terminator only has to fit in rx_buffer. Without this, a QoS 0 PUBLISH"
	print "         with an empty payload (after_topic == length) drops the connection. */"
	print "      if (((after_topic + (qos ? 2U : 0U)) > length) ||"
	print "          ((after_topic + (qos ? 2U : 1U)) > (u16_t)(sizeof(client->rx_buffer) - fixed_hdr_idx))) {"
	next
}
{ print }
' "$FILE" > "$TMP" && mv "$TMP" "$FILE"
echo "PREBUILD: applied lwIP MQTT empty payload fix: $FILE"
