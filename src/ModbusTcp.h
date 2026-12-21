/*
ModbusTcp.h - Modbus TCP on port 502, for Home Assistant, evcc, Node-RED and similar.

	gateway    AlphaRTU2TCP runs a Modbus TCP server and answers each request over RS485
	           (Modbus RTU) via AlphaBus, so repeat reads within 10s come from its cache.
	           Works with or without the Ethernet bridge.
	forwarded  The inverter has its own Modbus TCP server: requests are RELAYED to it by AlphaBus
	           (same cache and breaker), not port-forwarded.

Automatic mode starts the gateway at boot (so it's available whether or not there's an Ethernet
bridge), then whenever the inverter gets an Ethernet address its own port 502 is tested with a
real Modbus read (a normal one-register reply - an exception doesn't count).  If that works, the
gateway relays to it.  If the relay then fails (inverter address changed, server gone), it goes back
to RS485.

Functions 0x03, 0x06 and 0x10 - the ones AlphaESS document.  Anything else gets exception 01.
*/
#pragma once

#include <stdint.h>

namespace modbustcp
{
	enum class State { off, gateway, probing, forwarded };

	void begin();
	void loop();
	State state();
	const char* stateName();
	uint8_t clientCount();
}
