/*
ModbusTcp.h - Modbus TCP on port 502, for Home Assistant, evcc, Node-RED and similar.

	gateway    AlphaRTU2TCP runs a Modbus TCP server and answers each request over RS485
	           (Modbus RTU) via AlphaBus, so repeat reads within 10s come from its cache.
	           Works with or without the Ethernet bridge.
	forwarded  The inverter has its own Modbus TCP server; port 502 is forwarded to it.

Automatic mode starts the gateway at boot (so it's available whether or not there's an Ethernet
bridge), then whenever the inverter gets an Ethernet address its own port 502 is tested with a
real Modbus read.  If that works, the gateway hands over to forwarding.  If forwarded
connections then fail (inverter address changed, server gone), it goes back to the gateway.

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
