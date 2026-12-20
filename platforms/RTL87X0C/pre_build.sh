#!/bin/sh
# Pre-build steps for RTL87X0C (run from the repository root by the Makefile).

# lwIP 2.0.x MQTT client: an empty PUBLISH payload drops the MQTT connection.
sh platforms/lwip_mqtt_empty_payload_fix.sh sdk/OpenRTL87X0C/component/common/network/lwip/lwip_v2.0.2/src/apps/mqtt/mqtt.c
