// Xiaomi Smart Tower Fan 2 (xiaomi.fan.p45), tested on the fan with its stock MCU firmware.
// The MCU is wired to module GPIO21 (TX) and GPIO20 (RX), observed in a passive capture.
// Flag 26 selects the secondary UART, leaving the SDK console on GPIO16 and GPIO7 alone.
SetFlag 26 1
// Flags 10 and 2 publish build, IP, RSSI and uptime on connect and every minute,
// filling in Home Assistant's diagnostic entities.
SetFlag 10 1
SetFlag 2 1
DeviceInfo name "Xiaomi Smart Tower Fan 2"
DeviceInfo manufacturer Xiaomi
DeviceInfo model "Smart Tower Fan 2 (xiaomi.fan.p45)"
DeviceInfo setupAP Xiaomi-Fan-p45-%s
DeviceInfo hostname xiaomi-fan-p45-%s
startDriver MIoT 21 20
miotMap 2 1 1 bool 0 1 1
miotMap 2 5 2 int 1 100 1
miotMap 2 6 3 bool 0 1 1
miotMap 2 7 4 int 30 150 1 30
miotMap 2 3 5 int 0 2 1
miotMap 2 4 6 int 1 4 1
miotMap 12 2 7 int 0 480 1
miotMap 12 3 8 int 0 480 0
miotMap 5 1 9 bool 0 1 1
miotMap 7 1 10 bool 0 1 1
miotMap 11 1 11 bool 0 1 1
miotFan 1 2 3 4
miotFanEnum preset 5 Direct Natural Sleep
miotFanEnum profile 6 Lakeside Campsite Orchard Terraced_Field
// The natural-wind profiles appear as presets in Natural's place.
miotFanProfiles Natural
miotFanTimer 7 8
miotFanSwitch 9 Indicator_light
miotFanSwitch 10 Beeper
miotFanSwitch 11 Child_lock
// Optional: allow the fan's reset-button request to clear both saved Wi-Fi networks.
// miotAllowNetworkReset 1
scheduleHADiscovery 1
