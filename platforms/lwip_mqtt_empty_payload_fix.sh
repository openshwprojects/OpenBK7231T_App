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
# Idempotent. Works with LF and CRLF files.
# Exit 0 if applied or already applied; only warns (exit 0) if the file or the expected
# check is not found (e.g. an SDK that already has the fix); exit 1 if writing failed.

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

# Unique temp file next to the source, so that parallel builds sharing an SDK (e.g. RTL8710A
# and RTL8710B) never write to the same temp file; mv within the directory stays atomic.
if ! TMP=$(mktemp "$FILE.obk_tmp.XXXXXX"); then
	echo "PREBUILD: ERROR lwIP MQTT empty payload fix: could not create a temp file next to $FILE"
	exit 1
fi
# Lines are compared without a trailing CR, and written back with the file's own line ending.
if ! awk -v old="$OLD" '
function out(s) { print s eol }
{
	eol = ""
	line = $0
	if (sub(/\r$/, "", line)) eol = "\r"
}
line == "      /* Check length, add one byte even for QoS 0 so that zero termination will fit */" { held = $0; next }
held != "" && line != old { print held; held = "" }
line == old {
	held = ""
	out("      /* Backport of lwIP commit eea95459 (lwIP >= 2.1.0): the message must hold")
	out("         the topic (and packet id for QoS > 0); the extra byte for the zero")
	out("         terminator only has to fit in rx_buffer. Without this, a QoS 0 PUBLISH")
	out("         with an empty payload (after_topic == length) drops the connection. */")
	out("      if (((after_topic + (qos ? 2U : 0U)) > length) ||")
	out("          ((after_topic + (qos ? 2U : 1U)) > (u16_t)(sizeof(client->rx_buffer) - fixed_hdr_idx))) {")
	next
}
{ print }
END { if (held != "") print held }
' "$FILE" > "$TMP"; then
	rm -f "$TMP"
	echo "PREBUILD: ERROR lwIP MQTT empty payload fix: could not write $TMP"
	exit 1
fi
if ! grep -qF "$MARK" "$TMP" || grep -qF "$OLD" "$TMP"; then
	rm -f "$TMP"
	echo "PREBUILD: ERROR lwIP MQTT empty payload fix: replacement not written for $FILE"
	exit 1
fi
if ! mv "$TMP" "$FILE"; then
	rm -f "$TMP"
	echo "PREBUILD: ERROR lwIP MQTT empty payload fix: could not replace $FILE"
	exit 1
fi
echo "PREBUILD: applied lwIP MQTT empty payload fix: $FILE"
