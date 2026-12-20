# Issues encountered

Problems found while building and testing AlphaRTU2TCP on a SMILE-B3, what caused them as far as we
know, and what was done.  The main [README](../README.md) keeps only the advice you need to build one.

## The inverter switching the DB9 power off (December 2026) - one-off, not reproduced

**What happened.**  On the first evening at the inverter (2026-12-16) the dongle had just been removed,
the inverter had no network at all, and AlphaRTU2TCP was being restarted and updated over and over
while things were set up.  The box had also had power problems on the bench earlier that day (it
browned out until the buck was wired directly to the ESP32's 3V3 pin).  From 22:48:55, during a 3kW
grid charge and an over-the-air update, the EMS **switched the DB9's power off for 5-8 seconds about
every 75 seconds** (pin 9 measured at 0V).  It kept doing so all night.  AlphaRTU2TCP logged each one as
`reset reason: power on`, with no brownouts and no crashes.

**What it wasn't.**  Not load (W5500 unplugged and Home Assistant's polling stopped: still cycled),
and not heat (the buck was cold).

**Possible causes - none proven:**
- **The EMS resetting what it took for a hung dongle.**  It polls its Wi-Fi dongle over RS-232 on
  DB9 pins 2/3 (115200 baud, `AT+WIFI_STATE?`, `AT+C0_LINK?`, `AT+STA_EIRP?`) and AlphaRTU2TCP doesn't
  answer.  This was the theory at the time, but hours with no network and no answers since have
  never brought it back, so it can't be the whole story.
- **The dongle having only just come out.**  The EMS still had the Wi-Fi dongle as its network
  connection.  Putting the dongle back and swapping it out again didn't recreate it.
- **The evening's power events.**  The box had browned out repeatedly on the bench that day, and was
  plugged into and unplugged from the DB9's supply several times while it was set up - an inrush or
  a dip the EMS took as a fault on its dongle port is possible.
- **The moment it began**: a 3kW grid charge with AlphaRTU2TCP restarting for an update.  Recreated
  deliberately - no cut.

**What stopped it.**  Connecting the inverter's LAN through AlphaRTU2TCP's bridge (with a crossover
adapter) and letting it reach the cloud on 2026-12-17.  It then ran 11½ hours non-stop on DB9 power.

**Retests - none brought it back:**

| Date | Test | Result |
|---|---|---|
| 2026-12-19 08:21 | Bridge off: no network at all | 3h20m+ on DB9 power, no cuts (night 1 began 2h24m after the network went) |
| 2026-12-19 11:38 | Recreate night 1's moment: 3kW grid charge, then an over-the-air restart a minute in | One software restart, no power cut |
| 2026-12-19 11:52 | Put the original Wi-Fi dongle back until the cloud stopped showing *Network Type Ethernet* (it showed *unknown*), then swap AlphaRTU2TCP back in with the bridge off | 3h32m+ with no cuts and every RS485 read answered; the test was stopped there |

**Conclusion.**  A fault condition the EMS got into on the first evening, most likely from that
evening's mix of events above, not something it does to a dongle that never answers its AT polls.
It has not happened since: by 2026-12-20 the box had run days on DB9 power, including every retest
above and a full day afterwards with no unexplained restart.  Nothing in the firmware needed to
change.  If you ever see `reset reason: power on` about every 75 seconds, get the inverter online
through the bridge (that is what stopped it); if that isn't an option, power the box from USB or
build the hold-up below.  No AT-command emulation was
added, on purpose: it would need a MAX3232 and two more pins, and the evidence no longer calls for it.

The box counts its starts by cause in flash (`Start #N since first flash: ...`, repeated in the
15-minute `Up ...` log line), so power cuts show up in the network log even when nobody is watching.

## "LAN but no internet" silences RS485 - reproduced, still applies

With the bridge on and *Inverter cloud* off, the inverter keeps its link and address but can't
reach the internet.  The DB9 stayed powered, but **about 7 minutes later the SMILE-B3 stopped
answering RS485** - Modbus TCP, the panel and Home Assistant all went dark - and recovered when the
cloud came back (2026-12-18).  That is why *Inverter cloud* off shows a warning on the panel, and
why the README says a no-cloud build should have no inverter network at all (no W5500, or the bridge
off).

| Ethernet bridge | Inverter cloud | What the inverter sees | Result on a SMILE-B3 |
|---|---|---|---|
| on | on | online | Everything works on DB9 power |
| on | off | a network that leads nowhere | RS485 goes silent after ~7 minutes - avoid |
| off (or no W5500) | - | no network | RS485 fine; DB9 power cycled only on the first evening (above) |

## The hold-up supercapacitor - designed, not built

Designed while the DB9 cycling was still a live problem, to carry the box through each cut.  It
hasn't been built or tested, and since the cycling never came back it isn't needed.  It's kept
here in case anyone meets the cycling and can't use USB power.

![Hold-up: two Schottky diodes, a 22 ohm charge resistor with a bypass diode, and a supercapacitor at the buck's input](holdup.svg)

- **What it has to cover.**  Each cut lasts about 3-6 seconds (the network log shows 5-8 seconds
  offline, about 2 of which is the ESP32 starting again).  The box needs about 0.45W, so riding
  through 6 seconds takes about **2.7J**.
- **Recommended: two 3F, 3.0V low-ESR cylindrical supercapacitors in series** (1.5F, rated 6.0V),
  **with a 1kΩ resistor across each** to keep them sharing the voltage.
  - **Not coin-stack "memory backup" supercaps.**  They are sold as "1.5F 5.5V" too, but their tens
    of ohms of internal resistance can't deliver the box's 100-150mA.  Look for an ESR under 0.2Ω.
  - **2.7V cells** (e.g. the popular 3.3F 2.7V) are fine with a third 1N5819 in series.  That keeps
    the pair at about 5.2-5.3V (~2.6V per cell) instead of at their 5.4V limit.
  - Anything from 3F to 10F per cell works: bigger holds longer but takes longer to charge (a 10F
    pair ~9 minutes).
- **How it's wired.**
  - It's fed through **two 1N5819 Schottky diodes in series**.  They stop the capacitor feeding back
    into the DB9 and keep it below its rating.
  - It charges through a **22Ω 1W resistor**, so it can't pull a big surge from the inverter's port.
  - A **third 1N5819 across the resistor** lets it discharge freely into the buck.
- **How long it lasts.**  Between about 5.3V and the buck's 4.5V minimum it holds roughly 6J, which
  is about 13 seconds at full load.  It takes a couple of minutes to charge after the box first
  powers up.
- **Check your buck converter works down to 4.5V in** (MP1584-based modules do).
- **An ordinary electrolytic is far too small.**  A 3300µF capacitor at the buck input holds about
  0.013J between 5.3V and 4.5V: **around 30 milliseconds**.  (The 1000µF on the 3.3V rail didn't stop
  a single reset.)  Electrolytics smooth millisecond dips, not seconds.
- Parts: 2 × low-ESR cylindrical supercapacitors 3-10F, 2 × 1kΩ, 3-4 × 1N5819, 22Ω 1W.

## Other things that cost time

- **Brownouts as WiFi starts.**  Through breadboard rails and jumpers the ESP32 lost 0.5V and kept
  resetting as WiFi started.  Wire the buck's 3.3V straight to the ESP32's 3V3 pin with short, thick
  wires.  One of the 38-pin boards brownout-resets even on USB with nothing attached - a faulty
  regulator - so suspect the board if it happens on good power.
- **No link between the W5500 and the inverter.**  Neither has auto-MDIX, so a straight cable gives
  no link: use a crossover.
- **NAT enabled too early.**  NAT was switched on before the Ethernet interface was up and always
  failed; it's now switched on once the interface is running (`Bridge: NAT on`).
- **Mac on 169.254.x.x when testing the bridge.**  macOS Internet Sharing was on for the USB Ethernet
  adapter, which put it in `bridge100`, and the board's DHCP offers never reached macOS.  Turn
  Internet Sharing off for that adapter.
- **Negative or huge house load.**  Readers mixed register values of different ages from the cache.
  The power registers are now refreshed together as one set, and Home Assistant's load is clamped
  at 0.
