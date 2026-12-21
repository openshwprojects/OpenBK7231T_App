#!/bin/sh
# Pre-build steps for XR809 (run from the repository root by the Makefile).

# lwIP 2.0.x MQTT client: an empty PUBLISH payload drops the MQTT connection.
sh platforms/lwip_mqtt_empty_payload_fix.sh sdk/OpenXR809/project/oxr_sharedApp/my_lwip2_mqtt_replacement.c
