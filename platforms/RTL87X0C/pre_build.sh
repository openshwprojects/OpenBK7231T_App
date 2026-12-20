#!/bin/sh
# Pre-build patches for the RTL87X0C SDK (run from the repository root by the Makefile).

# lwIP 2.0.2 MQTT client: an empty PUBLISH payload drops the MQTT connection.
# Targeted backport of the upstream fix; the SDK stays on lwIP 2.0.2.
SDK=sdk/OpenRTL87X0C
PATCH=platforms/RTL87X0C/lwip_mqtt_empty_payload.diff
if patch -p1 -d "$SDK" --dry-run -R -s -f < "$PATCH" >/dev/null 2>&1; then
	echo "PREBUILD RTL87X0C: lwIP MQTT empty payload fix already applied"
elif patch -p1 -d "$SDK" -s -f < "$PATCH"; then
	echo "PREBUILD RTL87X0C: applied lwIP MQTT empty payload fix"
else
	echo "PREBUILD RTL87X0C: ERROR applying $PATCH"
	exit 1
fi
