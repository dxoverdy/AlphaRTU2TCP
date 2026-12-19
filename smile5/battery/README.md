# SMILE 5 battery link - notes

Can a non-AlphaESS battery (e.g. a DIY LFP/LTO pack with its own BMS) run a SMILE 5?

**What's known (2026-12-19):**
- The battery talks to the inverter over **CAN** (RJ45 cable from the battery to the inverter's BMS
  port - SMILE5 installation manual).  AlphaESS's SMILE5-BAT datasheet says the pack has CAN and
  RS-485.
- The *messages* on that CAN link aren't published.  AlphaESS only supports its own batteries, and
  no open project emulates an AlphaESS battery: the usual battery-emulator projects speak
  Pylontech / BYD / SMA / Solax / Sungrow-style protocols, not AlphaESS's.
- The SMILE 5 still reports battery type **24 = M4856-P** at 0x011A with no battery fitted, so its
  EMS remembers what it was paired with.  A substitute would have to look like an AlphaESS pack
  (type code, module count, BMS versions), not just send a generic "charge/discharge limits" set.

**The way in, if it's worth doing:** listen to a real AlphaESS pack (an M4856-P or SMILE5-BAT) talking
to a SMILE 5 or B3 with a CAN sniffer, record the start-up and steady-state frames, then write a
translator from the DIY BMS (AntBMS, JK, Seplos...) to those frames - the same shape as the
AntBmsToCan project, aimed at AlphaESS instead of Pylontech.  Without a real pack to listen to, it's
guesswork.
