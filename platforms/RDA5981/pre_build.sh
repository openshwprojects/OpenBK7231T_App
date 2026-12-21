#!/bin/sh
# Pre-build steps for RDA5981 (run from the repository root by the Makefile).

# lwIP 2.0.x MQTT client: an empty PUBLISH payload drops the MQTT connection.
sh platforms/lwip_mqtt_empty_payload_fix.sh sdk/OpenRDA5981/features/net/FEATURE_LWIP/lwip-interface/mqtt.c
