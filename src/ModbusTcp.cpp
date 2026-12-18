#include "ModbusTcp.h"

#include <WiFi.h>

#include "config.h"
#include "AlphaBus.h"
#include "EthBridge.h"
#include "Inverter.h"
#include "Log.h"
#include "Settings.h"

namespace
{
	ModbusTcpMode mode = MODBUS_TCP_MODE;

	// Modbus TCP frame: 7 byte MBAP header (transaction id, protocol id, length, unit id) + PDU.
	constexpr size_t MBAP_HEADER = 7;
	constexpr size_t MAX_PDU = 253;
	constexpr size_t MAX_ADU = MBAP_HEADER + MAX_PDU;
	constexpr uint32_t CLIENT_IDLE_TIMEOUT_MS = 120000;
	constexpr uint32_t PROBE_TIMEOUT_MS = 2000;
	constexpr uint32_t PROBE_RETRY_MS = 60000;
	constexpr uint32_t FORWARD_RECHECK_MS = 5UL * 60 * 1000;
	constexpr uint8_t PROBE_ATTEMPTS = 3;

	constexpr uint8_t FN_READ_HOLDING = 0x03;
	constexpr uint8_t FN_WRITE_SINGLE = 0x06;
	constexpr uint8_t FN_WRITE_MULTIPLE = 0x10;
	constexpr uint16_t GRID_REGULATION = 0x1000;

	constexpr uint8_t EX_ILLEGAL_FUNCTION = 0x01;
	constexpr uint8_t EX_ILLEGAL_DATA_VALUE = 0x03;
	constexpr uint8_t EX_GATEWAY_PATH_UNAVAILABLE = 0x0A;
	constexpr uint8_t EX_GATEWAY_TARGET_NO_RESPONSE = 0x0B;

	struct ClientSlot
	{
		NetworkClient socket;
		uint8_t buffer[MAX_ADU];
		size_t length = 0;
		uint32_t lastActivity = 0;
		bool inUse = false;
	};

	NetworkServer server(MODBUS_TCP_PORT);
	ClientSlot clients[MODBUS_TCP_MAX_CLIENTS];
	modbustcp::State current = modbustcp::State::off;
	bool serverRunning = false;

	uint32_t probedIp = 0;
	uint8_t probeAttempts = 0;
	uint32_t lastProbe = 0;
	uint32_t lastForwardCheck = 0;

	uint16_t be16(const uint8_t* p) { return static_cast<uint16_t>((p[0] << 8) | p[1]); }

	void startServer()
	{
		if (!serverRunning)
		{
			server.begin();
			server.setNoDelay(true);
			serverRunning = true;
			LOGF("Modbus TCP: gateway listening on port %u", MODBUS_TCP_PORT);
		}
		bridge::setForwarding(false);
		current = modbustcp::State::gateway;
	}

	void stopServer()
	{
		for (ClientSlot& c : clients)
		{
			if (c.inUse)
			{
				c.socket.stop();
				c.inUse = false;
			}
		}
		if (serverRunning)
		{
			server.end();
			serverRunning = false;
		}
	}

	void sendPdu(ClientSlot& c, const uint8_t* header, const uint8_t* pdu, size_t pduLength)
	{
		uint8_t out[MAX_ADU];
		memcpy(out, header, 4);										// transaction + protocol id echoed
		const uint16_t length = static_cast<uint16_t>(pduLength + 1);	// unit id + PDU
		out[4] = static_cast<uint8_t>(length >> 8);
		out[5] = static_cast<uint8_t>(length & 0xFF);
		out[6] = header[6];											// unit id echoed
		memcpy(&out[MBAP_HEADER], pdu, pduLength);
		c.socket.write(out, MBAP_HEADER + pduLength);
	}

	void sendException(ClientSlot& c, const uint8_t* header, uint8_t function, uint8_t code)
	{
		const uint8_t pdu[] = { static_cast<uint8_t>(function | 0x80), code };
		sendPdu(c, header, pdu, sizeof(pdu));
	}

	// Turn a bus result into either the success PDU (already built) or the right exception.
	void reply(ClientSlot& c, const uint8_t* header, uint8_t function, ModbusResult r, uint8_t exceptionCode,
			   const uint8_t* pdu, size_t pduLength)
	{
		switch (r)
		{
		case ModbusResult::ok: sendPdu(c, header, pdu, pduLength); break;
		case ModbusResult::exception: sendException(c, header, function, exceptionCode); break;
		case ModbusResult::invalid: sendException(c, header, function, EX_ILLEGAL_DATA_VALUE); break;
		default: sendException(c, header, function, EX_GATEWAY_TARGET_NO_RESPONSE); break;
		}
	}

	void handleRequest(ClientSlot& c, const uint8_t* adu, size_t pduLength)
	{
		const uint8_t* header = adu;
		const uint8_t* pdu = adu + MBAP_HEADER;
		const uint8_t function = pdu[0];
		uint8_t exceptionCode = 0;

		const bool write = function == FN_WRITE_SINGLE || function == FN_WRITE_MULTIPLE;
		if ((function != FN_READ_HOLDING && !write) || (write && !settings::get().modbusTcpWrites))
		{
			sendException(c, header, function, EX_ILLEGAL_FUNCTION);
			return;
		}
		if (!inverter::online())
		{
			sendException(c, header, function, EX_GATEWAY_PATH_UNAVAILABLE);
			return;
		}

		switch (function)
		{
		case FN_READ_HOLDING:
		{
			if (pduLength != 5) { sendException(c, header, function, EX_ILLEGAL_DATA_VALUE); return; }
			const uint16_t start = be16(&pdu[1]);
			const uint16_t count = be16(&pdu[3]);
			uint16_t values[125];
			const ModbusResult r = (count >= 1 && count <= 125) ? bus::read(start, count, values, true, &exceptionCode) : ModbusResult::invalid;
			uint8_t out[2 + 250];
			size_t n = 0;
			if (r == ModbusResult::ok)
			{
				out[n++] = FN_READ_HOLDING;
				out[n++] = static_cast<uint8_t>(count * 2);
				for (uint16_t i = 0; i < count; i++)
				{
					out[n++] = static_cast<uint8_t>(values[i] >> 8);
					out[n++] = static_cast<uint8_t>(values[i] & 0xFF);
				}
			}
			reply(c, header, function, r, exceptionCode, out, n);
			break;
		}
		case FN_WRITE_SINGLE:
		{
			if (pduLength != 5) { sendException(c, header, function, EX_ILLEGAL_DATA_VALUE); return; }
			const ModbusResult r = bus::writeSingle(be16(&pdu[1]), be16(&pdu[3]), &exceptionCode);
			reply(c, header, function, r, exceptionCode, pdu, 5);		// Success echoes the request
			break;
		}
		case FN_WRITE_MULTIPLE:
		{
			const uint16_t start = be16(&pdu[1]);
			const uint16_t count = pduLength >= 6 ? be16(&pdu[3]) : 0;
			const uint8_t byteCount = pduLength >= 6 ? pdu[5] : 0;
			if (count < 1 || count > 123 || byteCount != count * 2 || pduLength != 6u + byteCount)
			{
				sendException(c, header, function, EX_ILLEGAL_DATA_VALUE);
				return;
			}
			uint16_t values[123];
			for (uint16_t i = 0; i < count; i++)
			{
				values[i] = be16(&pdu[6 + i * 2]);
			}
			const ModbusResult r = bus::writeMultiple(start, values, count, &exceptionCode);
			reply(c, header, function, r, exceptionCode, pdu, 5);		// fn, start, quantity
			break;
		}
		}
		inverter::flashLed();
	}

	void serviceClient(ClientSlot& c, uint32_t now)
	{
		if (!c.socket.connected() || now - c.lastActivity >= CLIENT_IDLE_TIMEOUT_MS)
		{
			c.socket.stop();
			c.inUse = false;
			return;
		}
		while (c.socket.available() && c.length < sizeof(c.buffer))
		{
			const int got = c.socket.read(c.buffer + c.length, sizeof(c.buffer) - c.length);
			if (got <= 0) break;
			c.length += got;
			c.lastActivity = now;
		}
		if (c.length < MBAP_HEADER)
		{
			return;
		}
		const uint16_t protocol = be16(&c.buffer[2]);
		const uint16_t length = be16(&c.buffer[4]);		// unit id + PDU
		if (protocol != 0 || length < 2 || length > MAX_PDU + 1)
		{
			LOGF("Modbus TCP: malformed header, closing connection");
			c.socket.stop();
			c.inUse = false;
			return;
		}
		const size_t frameLength = 6 + length;
		if (c.length < frameLength)
		{
			return;
		}
		// One request per client per pass of the main loop keeps the panel and OTA responsive.
		handleRequest(c, c.buffer, length - 1);
		memmove(c.buffer, c.buffer + frameLength, c.length - frameLength);
		c.length -= frameLength;
	}

	void acceptClients(uint32_t now)
	{
		NetworkClient incoming = server.accept();
		if (!incoming)
		{
			return;
		}
		for (ClientSlot& c : clients)
		{
			if (!c.inUse)
			{
				c.socket = incoming;
				c.socket.setNoDelay(true);
				c.length = 0;
				c.lastActivity = now;
				c.inUse = true;
				LOGF("Modbus TCP: client %s connected", incoming.remoteIP().toString().c_str());
				return;
			}
		}
		LOGF("Modbus TCP: refusing client, %u already connected", MODBUS_TCP_MAX_CLIENTS);
		incoming.stop();
	}

	/*
	Does the inverter run its own Modbus TCP server?  A port that's open but doesn't answer a
	real Modbus read doesn't count.
	*/
	bool inverterAnswersModbusTcp(IPAddress ip)
	{
		NetworkClient probe;
		if (!probe.connect(ip, MODBUS_TCP_PORT, PROBE_TIMEOUT_MS))
		{
			return false;
		}
		const uint8_t request[] = { 0xA2, 0x4D, 0, 0, 0, 6, ALPHA_SLAVE_ID, FN_READ_HOLDING, GRID_REGULATION >> 8, GRID_REGULATION & 0xFF, 0, 1 };
		probe.write(request, sizeof(request));
		uint8_t response[16];
		size_t got = 0;
		const uint32_t start = millis();
		while (got < 9 && millis() - start < PROBE_TIMEOUT_MS)
		{
			if (probe.available())
			{
				got += probe.read(response + got, sizeof(response) - got);
			}
			else
			{
				delay(5);
			}
		}
		probe.stop();
		return got >= 9 && response[0] == 0xA2 && response[1] == 0x4D && (response[7] & 0x7F) == FN_READ_HOLDING;
	}

	void automatic(uint32_t now)
	{
		const uint32_t ip = static_cast<uint32_t>(bridge::clientIp());

		// Forwarding to the inverter's own server rides on the NAT, so not with the cloud off.
		if (!settings::get().cloud)
		{
			if (current == modbustcp::State::forwarded)
			{
				LOGF("Modbus TCP: cloud setting off - back to gateway");
				probedIp = 0;
				startServer();
			}
			return;
		}

		if (current == modbustcp::State::forwarded)
		{
			// Fall back to the gateway if the inverter moved address or its server stopped answering.
			if (ip != probedIp || (now - lastForwardCheck >= FORWARD_RECHECK_MS && !inverterAnswersModbusTcp(IPAddress(ip))))
			{
				LOGF("Modbus TCP: inverter's own server unavailable - back to gateway");
				probedIp = 0;
				startServer();
			}
			if (now - lastForwardCheck >= FORWARD_RECHECK_MS)
			{
				lastForwardCheck = now;
			}
			return;
		}

		if (!ip)
		{
			return;
		}
		if (ip != probedIp)
		{
			probedIp = ip;
			probeAttempts = 0;
			lastProbe = now - PROBE_RETRY_MS;
		}
		// A few attempts, a minute apart, in case the inverter is still starting up.
		if (probeAttempts < PROBE_ATTEMPTS && now - lastProbe >= PROBE_RETRY_MS)
		{
			probeAttempts++;
			lastProbe = now;
			current = modbustcp::State::probing;
			LOGF("Modbus TCP: checking %s:%u for a native Modbus TCP server", IPAddress(ip).toString().c_str(), MODBUS_TCP_PORT);
			if (inverterAnswersModbusTcp(IPAddress(ip)))
			{
				LOGF("Modbus TCP: inverter has its own server - forwarding port %u to it", MODBUS_TCP_PORT);
				stopServer();
				bridge::setForwarding(true);
				current = modbustcp::State::forwarded;
				lastForwardCheck = now;
				return;
			}
			LOGF("Modbus TCP: no answer from the inverter - staying as gateway");
			current = modbustcp::State::gateway;
		}
	}
}

namespace modbustcp
{
	void begin()
	{
		mode = static_cast<ModbusTcpMode>(settings::get().modbusTcpMode);	// A change applies at the next start
		switch (mode)
		{
		case ModbusTcpMode::off:
			current = State::off;
			break;
		case ModbusTcpMode::forwardOnly:
			bridge::setForwarding(true);
			current = State::forwarded;
			break;
		case ModbusTcpMode::gatewayOnly:
		case ModbusTcpMode::automatic:
			startServer();	// Listening before WiFi is up is fine
			break;
		}
	}

	void loop()
	{
		const uint32_t now = millis();
		if (mode == ModbusTcpMode::automatic && bridge::started())
		{
			automatic(now);
		}
		if (!serverRunning || WiFi.status() != WL_CONNECTED)
		{
			return;
		}
		acceptClients(now);
		for (ClientSlot& c : clients)
		{
			if (c.inUse)
			{
				serviceClient(c, now);
			}
		}
	}

	State state() { return current; }

	const char* stateName()
	{
		switch (current)
		{
		case State::gateway: return "gateway";
		case State::probing: return "checking";
		case State::forwarded: return "inverter";
		default: return "off";
		}
	}

	uint8_t clientCount()
	{
		uint8_t n = 0;
		for (const ClientSlot& c : clients)
		{
			n += c.inUse ? 1 : 0;
		}
		return n;
	}
}
