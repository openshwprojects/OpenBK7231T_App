# MIoT serial MCU driver

The `MIoT` driver connects OpenBeken channels to Xiaomi MCU properties over the
module's selected UART. It uses CR-terminated ASCII at 115200 baud, 8N1. Select the
correct UART with the existing UART configuration flag before starting the driver;
the board's wiring determines the pins. The driver is enabled for BL602 and the
host simulator.

BL602 defaults to TX 16 and RX 7 on the primary UART, or TX 4 and RX 3 on the
secondary. If the board uses others, pass their GPIO numbers when starting the
driver. The two must not be a multiple of eight apart:

```text
startDriver MIoT [TXPin RXPin]
```

## Configuration

Start the driver, then configure each property with:

```text
miotMap SIID PIID Channel bool|int Min Max Writable [Step]
```

`Writable` is `0` for a read-only mapping and `1` for a writable mapping. `Step`
defaults to one and constrains outgoing values relative to `Min`. Boolean mappings
require bounds zero and one. Property identifiers and channels must be unique.
Mappings are recreated by the startup script after reboot.

Use channel commands or `miotSet SIID PIID Value` to request a write. `miotSet`
requires literal `true` or `false` for a boolean; channel writes use zero or one.
`miotRead SIID PIID` requests a fresh read and `miotPoll` refreshes every mapping.
For example, queue `miotSet 2 1 true` before `miotSet 2 5 37`: the p45 MCU ignores
speed and oscillation changes while power is off, even when its result says success.

## State and recovery

Network replies use `uap` while the setup AP is active, `cloud` with station Wi-Fi
and MQTT connected, and `local` with Wi-Fi alone. Disconnected devices report
`offline` if either saved SSID exists, otherwise `unprov`. AP mode takes precedence
over the shared Wi-Fi connected flag. The MCU's `cloud` state enables unsolicited
p45 button/timer notifications; the broker can be entirely local.

Changes coalesce until the next command poll, which sends `MIIO_net_change` after
any post-write readback. A direct `net` reply also synchronizes status; driver and
MCU restarts force resynchronization.

POSIX time requests use synchronized NTP when available; other time requests
return zero. Firmware update, factory reset, string/float properties, and actions
are not implemented. Events are acknowledged without a channel mapping.

Commands wait for the MCU's `get_down` poll. Background reads rotate and share
polls with queued writes; each write is followed by an independent read, including
after an error or a missing result. Success replies alone never establish channel
state. MCU change notifications and successful reads update channels without
echoing another write.
OpenBeken's ordinary channel commands initially change the local channel value;
readback reconciles it when the MCU leaves the requested value unchanged.
Rejected channel values are reconciled on the next driver tick, after the outer
GPIO and event callbacks finish. Incoming updates suppress their direct echo;
automations can still request another value on that same channel.

Outgoing values are checked against the configured type, bounds, and step.
Incoming values must match their type and bounds; a value between advertised steps
is retained when the MCU reports it. A malformed multi-property notification is
rejected as a whole. Unknown notifications are acknowledged and ignored.

The driver bounds its mappings, queue, and line buffer. A full queue rejects a new
entry. A transaction timeout
schedules a read without retrying the write, because an error can still have
side effects. Partial or oversized frames are discarded through the next CR. An
MCU `model` announcement clears queued pre-reset commands and schedules fresh
reads. Periodic reads also refresh mapped state. Stopping the driver or handing
its UART to another driver prevents further UART processing.

## Network recovery

MCU-requested Wi-Fi reset is disabled whenever the driver starts. Add
`miotAllowNetworkReset 1` after `startDriver MIoT` in the startup script to opt in.
Use `miotAllowNetworkReset 0` to reject future requests. An accepted request already
scheduled for reboot remains pending.

When enabled, the MCU's `restore` command without arguments is acknowledged and
clears both saved Wi-Fi networks through the normal configuration setters. The
existing deferred save and reboot path returns the module to AP setup. MQTT,
channel settings, property mappings, and LittleFS startup scripts are preserved.
The MCU may reset its own fan settings independently of the module.

Queued control writes are discarded, and new writes are rejected until reboot.
Repeated `restore` requests are acknowledged without clearing settings again or
postponing reboot. MCU identification and fresh reads can still resynchronize
channel state. Full factory erase and firmware updates remain outside this
handler. Until reboot, an accepted reset reports `unprov`.
