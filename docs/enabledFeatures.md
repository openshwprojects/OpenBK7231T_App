# Enabled features and drivers

Find your platform or a driver name with **Ctrl+F**. For example, search for `OpenBK7231N (powerMetering)` to check the power metering variant. For BK7231N, the standard image uses `default` and the alternate SDK build uses `OpenBK7231N_ALT`.

This table is a [verified build snapshot](https://github.com/openshwprojects/OpenBK7231T_App/actions/runs/50815009745). For an exact version, look for `enabledFeatures.md` on its [release page](https://github.com/openshwprojects/OpenBK7231T_App/releases). Older releases may predate the catalogue.

Builds with identical support share a row. Select a linked driver name to read its description. Drivers use their `startDriver` names and may require configuration or hardware.

<!-- driver-matrix -->

**Included in every build** — HA, LFS, MQTT, Script

HA = Home Assistant discovery, DGR = Tasmota Device Groups, LFS = LittleFS. DHT is built in where listed.

| Build (variant) | Additional features | Drivers |
| --- | --- | --- |
| OpenBK7231T (default) | Tasmota JSON, DHT | [ADCSmoother], [AHT2X], [Battery], [BL0937], [BL0942], [BL0942SPI], [BP1658CJ], [BP5758D], [Bridge], [CHT83XX], [CSE7766], [DDP], [DGR], [DoorSensor], [DS1820], [HTTPButtons], [Hue], [I2C], [IR], [IR_Proxy], [KP18058], [MDNS], [NTP], [PWMToggler], [RC], [Shutters], [SM2135], [SM2235], [SSDP], [tmSensor], [TuyaMCU], [Wemo] |
| OpenBK7231N (default)<br>OpenBK7231N_ALT (default)<br>OpenBK7231T_ALT (default)<br>OpenBK7231U (default)<br>OpenBK7238 (default) | Tasmota JSON, DHT | [ADCSmoother], [AHT2X], [Battery], [BL0937], [BL0942], [BL0942SPI], [BP1658CJ], [BP5758D], [Bridge], [CHT83XX], [CSE7766], [DDP], [DGR], [DoorSensor], [DS1820], [HTTPButtons], [Hue], [I2C], [IR], [IR_Proxy], [KP18058], [MDNS], [NTP], [PixelAnim], [PWMToggler], [RC], [Shutters], [SM15155E], [SM16703P], [SM2135], [SM2235], [SSDP], [tmSensor], [TuyaMCU], [Wemo] |
| OpenXR809 (default) | Tasmota JSON, Berry | [Battery], [DS1820], [Hue], [IR_Proxy], [NTP], [SSDP], [TinyIR_NEC], [tmSensor], [TuyaMCU], [Wemo] |
| OpenXR806 (default)<br>OpenXR806_DCDC (default) | Tasmota JSON, Berry, DHT | [AHT2X], [Battery], [DS1820], [Hue], [IR], [IR_Proxy], [MDNS], [NTP], [PixelAnim], [SM16703P], [SSDP], [TinyIR_NEC], [tmSensor], [TuyaMCU], [Wemo] |
| OpenXR872 (default) | Tasmota JSON | [DS1820], [Hue], [IR_Proxy], [NTP], [SSDP], [TinyIR_NEC], [Wemo] |
| OpenBL602 (default) | Tasmota JSON, DHT | [BL0937], [BL0942], [BP1658CJ], [BP5758D], [Bridge], [CHT83XX], [CSE7766], [DDP], [DGR], [DS1820], [IR], [IR_Proxy], [MDNS], [NTP], [PixelAnim], [SM16703P], [SM2135], [SM2235], [SSDP], [TinyIR_NEC], [Wemo] |
| OpenW800 (default) | Tasmota JSON, Berry, DHT | [AHT2X], [BMPI2C], [Charts], [CHT83XX], [DS1820], [I2C], [IR_Proxy], [LTR_ALS], [MDNS], [NTP], [OpenWeatherMap], [PixelAnim], [SHT3X], [SM16703P], [SSDP], [TinyIR_NEC] |
| OpenW600 (default) | Tasmota JSON, DHT | [BL0937], [DGR], [DS1820], [IR_Proxy], [MDNS], [NTP], [SSDP] |
| OpenTXW81X (default) | – | [NTP], [TXWCAM] |
| OpenLN882H (default) | Tasmota JSON, DHT | [BL0937], [BL0942], [BP1658CJ], [BP5758D], [DGR], [DS1820], [Hue], [IR], [IR_Proxy], [MDNS], [NTP], [OpenWeatherMap], [PixelAnim], [SM16703P], [SM2135], [SM2235], [SSDP], [TinyIR_NEC], [tmSensor], [TuyaMCU], [Wemo] |
| OpenTR6260 (default) | – | [AHT2X], [BMPI2C], [BP1658CJ], [BP5758D], [DS1820], [I2C], [IR_Proxy], [MDNS], [SM2135], [SM2235], [SSDP], [TinyIR_NEC], [Wemo] |
| OpenRTL8710A (default)<br>OpenRTL8710B (default) | Tasmota JSON, DHT | [AHT2X], [BL0937], [BL0942], [BMPI2C], [BP1658CJ], [BP5758D], [CHT83XX], [CSE7766], [DGR], [DS1820], [I2C], [IR_Proxy], [NTP], [PixelAnim], [SM16703P], [SM2135], [SM2235], [SSDP], [TCL], [TinyIR_NEC], [tmSensor], [TuyaMCU], [UartTCP], [Wemo] |
| OpenRTL87X0C (default) | Tasmota JSON, DHT | [AHT2X], [BL0937], [BL0942], [BMPI2C], [BP1658CJ], [BP5758D], [CHT83XX], [CSE7766], [DGR], [DS1820], [GaitekAC], [I2C], [IR], [IR_Proxy], [MDNS], [NTP], [PixelAnim], [SM16703P], [SM2135], [SM2235], [SSDP], [TCL], [TinyIR_NEC], [tmSensor], [TuyaMCU], [UartTCP], [Wemo] |
| OpenRTL8720D (default)<br>OpenRTL8721DA (default) | Tasmota JSON, BT Proxy, DHT | [AHT2X], [BL0937], [BL0942], [BMPI2C], [BP1658CJ], [BP5758D], [CHT83XX], [CSE7766], [DGR], [DS1820], [ESPHomeAPI], [I2C], [IR], [IR_Proxy], [NTP], [PixelAnim], [SM16703P], [SM2135], [SM2235], [SSDP], [TCL], [TinyIR_NEC], [tmSensor], [TuyaMCU], [UartTCP], [Wemo] |
| OpenECR6600 (default) | Tasmota JSON, Berry, DHT | [AHT2X], [BL0937], [BL0942], [BMPI2C], [BP1658CJ], [BP5758D], [DGR], [DS1820], [I2C], [IR_Proxy], [MDNS], [NTP], [SM2135], [SM2235], [SSDP], [tmSensor], [TuyaMCU], [Wemo] |
| OpenRDA5981 (default) | – | [AHT2X], [I2C] |
| OpenRTL8720E (default) | Tasmota JSON, DHT | [AHT2X], [BL0937], [BL0942], [BMPI2C], [BP1658CJ], [BP5758D], [CHT83XX], [CSE7766], [DGR], [DS1820], [I2C], [IR], [IR_Proxy], [NTP], [PixelAnim], [SM16703P], [SM2135], [SM2235], [SSDP], [TCL], [TinyIR_NEC], [tmSensor], [TuyaMCU], [UartTCP], [Wemo] |
| OpenLN8825 (default) | Tasmota JSON | [BP1658CJ], [BP5758D], [DGR], [IR], [IR_Proxy], [NTP], [SM2135], [SM2235], [SSDP], [Test], [TinyIR_NEC] |
| OpenGD32VW553 (default) | Tasmota JSON | [BP1658CJ], [BP5758D], [IR_Proxy], [MDNS], [PixelAnim], [SM16703P], [SM2135], [SM2235], [SSDP], [TinyIR_NEC], [tmSensor], [TuyaMCU] |
| OpenBK7236 (default)<br>OpenBK7239N (default) | DHT | [AHT2X], [BL0937], [BL0942], [BMPI2C], [BP1658CJ], [BP5758D], [CHT83XX], [DS1820], [I2C], [IR], [IR_Proxy], [MDNS], [PixelAnim], [SM16703P], [SM2135], [SM2235], [SSDP], [Test], [TinyIR_NEC], [tmSensor], [TuyaMCU], [Wemo] |
| OpenRTL8196C (default) | Tasmota JSON, Berry | [DGR], [FTP], [HTTPButtons], [Hue], [MDNS], [NTP], [SMB], [SSDP], [Wemo] |
| OpenMT7687 (default) | Tasmota JSON, DHT | [AHT2X], [BL0937], [BMPI2C], [BP1658CJ], [BP5758D], [DGR], [DS1820], [I2C], [NTP], [SM2135], [SM2235], [SSDP], [Wemo] |
| OpenBK7231T (berry) | Tasmota JSON, Berry, DHT | [ADCSmoother], [AHT2X], [Battery], [BL0937], [BL0942], [BL0942SPI], [BP1658CJ], [BP5758D], [Bridge], [CHT83XX], [CSE7766], [DDP], [DGR], [DoorSensor], [DS1820], [HTTPButtons], [Hue], [I2C], [IR], [IR_Proxy], [KP18058], [MDNS], [NTP], [PWMToggler], [RC], [Shutters], [SM2135], [SM2235], [SSDP], [tmSensor], [TuyaMCU], [Wemo] |
| OpenBK7231T (tuyaMCU)<br>OpenBK7231N (tuyaMCU) | Tasmota JSON, Berry | [DDP], [DGR], [DoorSensor], [HTTPButtons], [Hue], [IR_Proxy], [MDNS], [NTP], [PWMToggler], [RC], [Shutters], [SSDP], [tmSensor], [TuyaMCU], [Wemo] |
| OpenBK7231T (powerMetering)<br>OpenBK7231N (powerMetering) | Tasmota JSON, Berry | [BL0937], [BL0939SPI], [BL0942], [BL0942SPI], [Bridge], [CSE7766], [DDP], [DGR], [DoorSensor], [HTTPButtons], [Hue], [IR_Proxy], [MDNS], [NTP], [PWMToggler], [RC], [Shutters], [SSDP], [Wemo] |
| OpenBK7231T (irRemoteESP)<br>OpenBK7231N (irRemoteESP)<br>OpenBK7238 (irRemoteESP) | Tasmota JSON, Berry | [DGR], [DoorSensor], [HTTPButtons], [Hue], [IR], [IR_Proxy], [MDNS], [NTP], [PWMToggler], [RC], [Shutters], [SSDP], [Wemo] |
| OpenBK7231T (sensors) | Tasmota JSON, DHT | [ADCSmoother], [AHT2X], [Battery], [BMP280], [BMPI2C], [BP1658CJ], [BP5758D], [CHT83XX], [DDP], [DGR], [DoorSensor], [DS1820], [DS1820_FULL], [HTTPButtons], [Hue], [I2C], [IR], [IR_Proxy], [KP18058], [MDNS], [NTP], [PWMToggler], [RC], [SHT3X], [Shutters], [SM2135], [SM2235], [SSDP], [Wemo] |
| OpenBK7231N (berry)<br>OpenBK7238 (berry) | Tasmota JSON, Berry, DHT | [ADCSmoother], [AHT2X], [Battery], [BL0937], [BL0942], [BL0942SPI], [BP1658CJ], [BP5758D], [Bridge], [CHT83XX], [CSE7766], [DDP], [DGR], [DoorSensor], [DS1820], [HTTPButtons], [Hue], [I2C], [IR], [IR_Proxy], [KP18058], [MDNS], [NTP], [PixelAnim], [PWMToggler], [RC], [Shutters], [SM15155E], [SM16703P], [SM2135], [SM2235], [SSDP], [tmSensor], [TuyaMCU], [Wemo] |
| OpenBK7231N (sensors) | Tasmota JSON, DHT | [ADCSmoother], [AHT2X], [Battery], [BMP280], [BMPI2C], [BP1658CJ], [BP5758D], [CHT83XX], [DDP], [DGR], [DoorSensor], [DS1820], [DS1820_FULL], [HTTPButtons], [Hue], [I2C], [IR], [IR_Proxy], [KP18058], [MDNS], [NTP], [PixelAnim], [PWMToggler], [RC], [SHT3X], [Shutters], [SM15155E], [SM16703P], [SM2135], [SM2235], [SSDP], [Wemo] |
| OpenBK7231N (hlw8112) | Tasmota JSON | [Bridge], [DDP], [DGR], [DoorSensor], [HLW8112SPI], [HTTPButtons], [Hue], [IR_Proxy], [MDNS], [NTP], [PWMToggler], [RC], [Shutters], [SSDP], [tmSensor], [TuyaMCU], [Wemo] |
| OpenBK7231N (battery)<br>OpenBK7238 (battery) | Tasmota JSON, DHT | [ADCSmoother], [AHT2X], [Battery], [BMPI2C], [CHT83XX], [DDP], [DGR], [DoorSensor], [DS1820], [DS1820_FULL], [Hue], [I2C], [IR_Proxy], [MDNS], [NTP], [PWMToggler], [RC], [SHT3X], [Shutters], [SSDP], [tmSensor], [TuyaMCU], [Wemo] |
| OpenBL602 (berry) | Tasmota JSON, Berry, DHT | [BL0937], [BL0942], [BP1658CJ], [BP5758D], [Bridge], [CHT83XX], [CSE7766], [DDP], [DGR], [DS1820], [IR], [IR_Proxy], [MDNS], [NTP], [PixelAnim], [SM16703P], [SM2135], [SM2235], [SSDP], [TinyIR_NEC], [Wemo] |
| OpenBK7252 (default) | Tasmota JSON, DHT | [ADCSmoother], [AHT2X], [Battery], [BP1658CJ], [BP5758D], [CHT83XX], [DDP], [DGR], [DoorSensor], [DS1820], [HTTPButtons], [Hue], [I2C], [IR], [IR_Proxy], [KP18058], [MDNS], [NTP], [PixelAnim], [PWMToggler], [RC], [Shutters], [SM15155E], [SM16703P], [SM2135], [SM2235], [SSDP], [Wemo] |
| OpenBK7252N (default) | Tasmota JSON, DHT | [ADCSmoother], [AHT2X], [Battery], [BKAudio], [BKCharge], [BKRTC], [BKSDCard], [BP1658CJ], [BP5758D], [CHT83XX], [DDP], [DGR], [DoorSensor], [DS1820], [HTTPButtons], [Hue], [I2C], [IR], [IR_Proxy], [KP18058], [MDNS], [NTP], [PixelAnim], [PWMToggler], [RC], [Shutters], [SM15155E], [SM16703P], [SM2135], [SM2235], [SSDP], [Wemo] |
| OpenBK7238 (btproxy)<br>OpenBK7231N_ALT (btproxy) | Tasmota JSON, BT Proxy, DHT | [ADCSmoother], [AHT2X], [Battery], [BL0937], [BL0942], [BL0942SPI], [BP1658CJ], [BP5758D], [Bridge], [CHT83XX], [CSE7766], [DDP], [DGR], [DoorSensor], [DS1820], [ESPHomeAPI], [HTTPButtons], [Hue], [I2C], [IR], [IR_Proxy], [KP18058], [MDNS], [NTP], [PixelAnim], [PWMToggler], [RC], [Shutters], [SM15155E], [SM16703P], [SM2135], [SM2235], [SSDP], [tmSensor], [TuyaMCU], [Wemo] |
| OpenRTL87X0C (btproxy) | Tasmota JSON, BT Proxy, DHT | [AHT2X], [BL0937], [BL0942], [BMPI2C], [BP1658CJ], [BP5758D], [CHT83XX], [CSE7766], [DGR], [DS1820], [ESPHomeAPI], [GaitekAC], [I2C], [IR_Proxy], [MDNS], [NTP], [PixelAnim], [SM16703P], [SM2135], [SM2235], [SSDP], [TCL], [TinyIR_NEC], [tmSensor], [TuyaMCU], [UartTCP], [Wemo] |
| OpenLN882H (btproxy) | Tasmota JSON, BT Proxy, DHT | [BL0937], [BL0942], [BP1658CJ], [BP5758D], [DGR], [DS1820], [ESPHomeAPI], [Hue], [IR], [IR_Proxy], [MDNS], [NTP], [OpenWeatherMap], [PixelAnim], [SM16703P], [SM2135], [SM2235], [SSDP], [TinyIR_NEC], [tmSensor], [TuyaMCU], [Wemo] |
| OpenESP32C2 (2M)<br>OpenESP32C3 (2M) | Tasmota JSON, DHT | [AHT2X], [Battery], [BL0937], [BMPI2C], [BP1658CJ], [BP5758D], [Charts], [CHT83XX], [DDP], [DGR], [DS1820], [Hue], [I2C], [IR_Proxy], [NTP], [PixelAnim], [SM16703P], [SM2135], [SM2235], [SSDP], [TinyIR_NEC], [tmSensor], [TuyaMCU], [Wemo] |
| OpenESP32 (4M)<br>OpenESP32C3 (4M)<br>OpenESP32C6 (4M)<br>OpenESP32S3 (4M) | Tasmota JSON, Berry, DHT | [AHT2X], [Battery], [BL0937], [BMPI2C], [BP1658CJ], [BP5758D], [Charts], [CHT83XX], [DDP], [DGR], [DMX], [DS1820], [Hue], [I2C], [IR_Proxy], [MDNS], [mqttServer], [NTP], [PixelAnim], [SM16703P], [SM2135], [SM2235], [SSDP], [TCA9554], [TinyIR_NEC], [tmSensor], [TuyaMCU], [Wemo] |
| OpenESP32 (xiaomiCompact4) | Tasmota JSON, DHT | [AHT2X], [Battery], [BL0937], [BMPI2C], [BP1658CJ], [BP5758D], [Charts], [CHT83XX], [DDP], [DGR], [DS1820], [Hue], [I2C], [IR_Proxy], [MDNS], [NTP], [PixelAnim], [SM16703P], [SM2135], [SM2235], [SSDP], [TinyIR_NEC], [tmSensor], [TuyaMCU], [Wemo], [XiaomiCompact4] |
| OpenESP32C2 (4M)<br>OpenESP32S2 (4M)<br>OpenESP32C5 (4M)<br>OpenESP32C61 (4M) | Tasmota JSON, Berry, DHT | [AHT2X], [Battery], [BL0937], [BMPI2C], [BP1658CJ], [BP5758D], [Charts], [CHT83XX], [DDP], [DGR], [DMX], [DS1820], [Hue], [I2C], [IR_Proxy], [mqttServer], [NTP], [PixelAnim], [SM16703P], [SM2135], [SM2235], [SSDP], [TCA9554], [TinyIR_NEC], [tmSensor], [TuyaMCU], [Wemo] |
| OpenESP8266 (default) | Tasmota JSON | [BL0937], [BP1658CJ], [BP5758D], [DGR], [DS1820], [MDNS], [NTP], [SM2135], [SM2235], [SSDP], [tmSensor], [TuyaMCU] |

[ADCSmoother]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-adcsmoother
[AHT2X]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-aht2x
[Battery]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-battery
[BKAudio]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-bkaudio
[BKCharge]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-bkcharge
[BKRTC]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-bkrtc
[BKSDCard]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-bksdcard
[BL0937]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-bl0937
[BL0939SPI]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-bl0939spi
[BL0942]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-bl0942
[BL0942SPI]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-bl0942spi
[BMP280]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-bmp280
[BMPI2C]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-bmpi2c
[BP1658CJ]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-bp1658cj
[BP5758D]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-bp5758d
[Bridge]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-bridge
[Charts]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-charts
[CHT83XX]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-cht83xx
[CSE7766]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-cse7766
[DDP]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-ddp
[DGR]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-dgr
[DMX]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-dmx
[DoorSensor]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-doorsensor
[DS1820]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-ds1820
[DS1820_FULL]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-ds1820_full
[ESPHomeAPI]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-esphomeapi
[FTP]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-ftp
[GaitekAC]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-gaitekac
[HLW8112SPI]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-hlw8112spi
[HTTPButtons]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-httpbuttons
[Hue]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-hue
[I2C]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-i2c
[IR]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-ir
[IR_Proxy]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-ir_proxy
[KP18058]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-kp18058
[LTR_ALS]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-ltr_als
[MDNS]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-mdns
[mqttServer]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-mqttserver
[NTP]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-ntp
[OpenWeatherMap]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-openweathermap
[PixelAnim]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-pixelanim
[PWMToggler]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-pwmtoggler
[RC]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-rc
[SHT3X]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-sht3x
[Shutters]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-shutters
[SM15155E]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-sm15155e
[SM16703P]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-sm16703p
[SM2135]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-sm2135
[SM2235]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-sm2235
[SMB]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-smb
[SSDP]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-ssdp
[TCA9554]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-tca9554
[TCL]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-tcl
[Test]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-test
[TinyIR_NEC]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-tinyir_nec
[tmSensor]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-tmsensor
[TuyaMCU]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-tuyamcu
[TXWCAM]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-txwcam
[UartTCP]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-uarttcp
[Wemo]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-wemo
[XiaomiCompact4]: https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md#driver-xiaomicompact4

<!-- /driver-matrix -->

<details>
<summary>Build artifacts and maintenance</summary>

For pull requests, open the **Build App** run and download **enabledFeatures** under **Artifacts**. Branch and PR runs also include the catalogue in the **Merge Artifacts** job summary and combined artifact. Expand **Firmware filenames by build** there to see packaged files. GitHub Releases may publish only a subset.

Only pushes to the upstream `main` branch check this snapshot. If it differs, the **Merge Artifacts** job summary shows a maintenance note. Copy the matrix from that run’s `enabledFeatures.md` between the `driver-matrix` comments above and update the snapshot link. Include the common features, legend and driver link definitions, leaving out the build identifier and filenames.

## How it works

In a disposable CI checkout, `scripts/enabled_features.py prepare` adds temporary preprocessor markers beside the entries in `g_drivers` in `src/driver/drv_main.c`. The firmware compiler reports the selected names and feature flags together. No platform definitions or variant numbers are reproduced in the generator.

The build saves a small JSON manifest with its firmware. The merge job checks the manifests against the workflow matrix and packaged files before publishing the catalogue. If a record is missing, ambiguous or incomplete, inspect the catalogue steps in the build and merge logs. CI omits the catalogue and can still distribute the firmware.

## Local checks

From the repository root with Python 3, PyYAML and GCC installed, run:

```sh
python3 -m unittest discover -s scripts -p test_enabled_features.py
```

Set `CC` to a GCC executable to use a cross-compiler. To regenerate from an existing run, unpack the individual firmware artifacts together into one directory and use the matching source revision:

```sh
python3 scripts/enabled_features.py render <directory> <version> <commit>
```

The command writes `enabledFeatures.md` in that directory. Only run `prepare` in a disposable checkout because it edits the driver source in place.

</details>
