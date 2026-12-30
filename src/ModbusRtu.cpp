#include "ModbusRtu.h"

#include "config.h"
#include "pins.h"
#include "Log.h"

// Manufacturer function codes whose reply is shaped like a read (fn, byteCount, data[byteCount]),
// listed in config.h, e.g. Sofar's passive-mode 0x42 and heartbeat 0x49.  None by default.
#ifndef RTU_BYTE_COUNTED_VENDOR_FUNCTIONS
#define RTU_BYTE_COUNTED_VENDOR_FUNCTIONS
#endif

namespace
{
	constexpr uint8_t FN_WRITE_SINGLE = 0x06;
	constexpr uint8_t FN_WRITE_MULTIPLE = 0x10;

	// Replies that carry a byte count: the standard reads (0x01-0x04) and any vendor ones above.
	bool byteCounted(uint8_t fn)
	{
		if (fn >= 0x01 && fn <= 0x04) return true;
		static const uint8_t VENDOR[] = { 0 RTU_BYTE_COUNTED_VENDOR_FUNCTIONS };	// 0: keeps it non-empty
		for (size_t i = 1; i < sizeof(VENDOR); i++)
		{
			if (VENDOR[i] == fn) return true;
		}
		return false;
	}
}

const char* modbusResultName(ModbusResult r)
{
	switch (r)
	{
	case ModbusResult::ok: return "ok";
	case ModbusResult::exception: return "slaveError";
	case ModbusResult::noResponse: return "noResponse";
	case ModbusResult::tooShort: return "responseTooShort";
	case ModbusResult::badCrc: return "invalidFrame";
	case ModbusResult::invalid: return "invalidRequest";
	}
	return "?";
}

const char* modbusResultShort(ModbusResult r)
{
	switch (r)
	{
	case ModbusResult::ok: return "OK";
	case ModbusResult::exception: return "SLA-ERROR";
	case ModbusResult::noResponse: return "NO-RSP";
	case ModbusResult::tooShort: return "RSP-SHORT";
	case ModbusResult::badCrc: return "RSP-BADCRC";
	case ModbusResult::invalid: return "BAD-REQ";
	}
	return "?";
}

ModbusRtu::ModbusRtu() : _serial(RS485_UART_NUM), _minIntervalMs(RS485_MIN_COMMAND_INTERVAL_MS),
	_replyTimeoutMs(RS485_BYTE_TIMEOUT_MS)
{
}

namespace
{
	// Modbus RTU's 3.5-character frame gap (11 bits a character); a fixed 1.75ms above 19200 baud.
	uint32_t frameGapMicros(uint32_t baud)
	{
		return baud > 19200 ? 1750 : 38500000UL / baud;
	}
}

void ModbusRtu::begin(uint32_t baudRate, uint8_t slaveId)
{
	_slaveId = slaveId;
	_baudRate = baudRate;
	_t35us = frameGapMicros(_baudRate);
	pinMode(PIN_RS485_DE_RE, OUTPUT);
	digitalWrite(PIN_RS485_DE_RE, LOW);
	_serial.begin(_baudRate, SERIAL_8N1, PIN_RS485_RX, PIN_RS485_TX);
}

void ModbusRtu::setBaudRate(uint32_t baudRate)
{
	_serial.flush();
	_baudRate = baudRate;
	_t35us = frameGapMicros(_baudRate);
	_serial.updateBaudRate(_baudRate);
}

uint16_t ModbusRtu::crc16(const uint8_t* data, size_t length)
{
	uint16_t crc = 0xFFFF;
	for (size_t i = 0; i < length; i++)
	{
		crc ^= data[i];
		for (uint8_t bit = 0; bit < 8; bit++)
		{
			const bool lsb = crc & 1;
			crc >>= 1;
			if (lsb)
			{
				crc ^= 0xA001;
			}
		}
	}
	return crc;
}

// After a failed or garbled exchange, let the line go quiet before anything else is sent: a slow
// inverter's late reply to THIS request would otherwise be taken as the reply to the NEXT one
// (seen on a SMILE-B3 whose EMS had slowed down: grid power read as 32000, which was a dispatch
// register's value).  Modbus RTU replies don't say which registers they are, so the only safe
// thing is to swallow everything until 300ms of silence (2s at most).
ModbusResult ModbusRtu::failAndDrain(ModbusResult r)
{
	constexpr uint32_t QUIET_MS = 300;
	constexpr uint32_t MAX_DRAIN_MS = 2000;
	const uint32_t start = millis();
	uint32_t lastByte = millis();
	size_t drained = 0;
	while (millis() - lastByte < QUIET_MS && millis() - start < MAX_DRAIN_MS)
	{
		if (_serial.available())
		{
			_serial.read();
			drained++;
			lastByte = millis();
			_lastRxMicros = micros();
		}
		else
		{
			delay(1);
		}
	}
	if (drained)
	{
		LOGF("RTU: discarded %u late byte%s after a failed request", static_cast<unsigned>(drained), drained == 1 ? "" : "s");
	}
	_lastFinished = millis();
	return r;
}

bool ModbusRtu::waitForByte()
{
	const uint32_t start = millis();
	while (!_serial.available())
	{
		if (millis() - start >= _replyTimeoutMs)
		{
			return false;
		}
		delay(1);
	}
	return true;
}

void ModbusRtu::dump(bool transmit, const uint8_t* frame, size_t length)
{
#ifdef RTU_DEBUG_TX_RX
	// One line, so it also reaches the network log intact.  256 bytes covers frames up to 83 bytes;
	// longer ones are cut short with "...".
	char line[256];
	size_t used = snprintf(line, sizeof(line), "%s", transmit ? "Tx:" : "Rx:");
	for (size_t i = 0; i < length && used + 8 < sizeof(line); i++)
	{
		used += snprintf(line + used, sizeof(line) - used, " %02X", frame[i]);
	}
	if (used + 8 >= sizeof(line))
	{
		snprintf(line + used, sizeof(line) - used, " ...");
	}
	logPrintf("%s%s\r\n", line, length ? "" : " nothing");
#else
	(void)transmit;
	(void)frame;
	(void)length;
#endif
}

/*
transact

Reply length depends on the function code:
	0x01-0x04 read:	fn, byteCount, data[byteCount] (also RTU_BYTE_COUNTED_VENDOR_FUNCTIONS)
	0x06 / 0x10:	fn + 4 bytes (address and value / quantity echoed)
	exception:		fn | 0x80, code
Every byte is bounds checked against the frame buffer.
*/
ModbusResult ModbusRtu::transact(const uint8_t* request, size_t requestLength, uint8_t* reply, size_t& replyLength)
{
	replyLength = 0;
	if (requestLength == 0 || requestLength > MAX_PDU)
	{
		return ModbusResult::invalid;
	}

	// Optional pacing between commands (AlphaESS V1.23: "Befehlsintervall > 300 ms").
	while (_minIntervalMs && millis() - _lastFinished < _minIntervalMs)
	{
		delay(1);
	}

	uint8_t frame[MAX_ADU];
	frame[0] = _slaveId;
	memcpy(&frame[1], request, requestLength);
	const uint16_t crc = crc16(frame, requestLength + 1);
	frame[requestLength + 1] = crc & 0xFF;
	frame[requestLength + 2] = crc >> 8;
	const size_t frameLength = requestLength + 3;

	// Frame gap: the line must have been quiet for 3.5 characters, so we never talk over the end of a
	// (late) reply.  Anything arriving meanwhile is stale and thrown away; give up waiting after 300ms.
	size_t stale = 0;
	const uint32_t gapStart = millis();
	while (micros() - _lastRxMicros < _t35us || _serial.available())
	{
		if (millis() - gapStart >= 300) break;
		if (_serial.available())
		{
			_serial.read();
			_lastRxMicros = micros();
			stale++;
		}
	}
	while (_serial.available())
	{
		_serial.read();
		stale++;
	}
	if (stale)
	{
		LOGF("RTU: discarded %u stale byte%s before sending", static_cast<unsigned>(stale), stale == 1 ? "" : "s");
	}
	digitalWrite(PIN_RS485_DE_RE, HIGH);
	dump(true, frame, frameLength);
	_serial.write(frame, frameLength);
	_serial.flush();		// Returns once the last bit has gone
	digitalWrite(PIN_RS485_DE_RE, LOW);

	// Receive
	size_t received = 0;
	size_t expected = 5;	// Shortest valid reply: id, fn|0x80, code, crc, crc
	bool timedOut = false;
	while (received < expected)
	{
		if (!waitForByte())
		{
			timedOut = true;
			break;
		}
		const uint8_t b = static_cast<uint8_t>(_serial.read());
		_lastRxMicros = micros();
		if (received == 0 && b != _slaveId)
		{
			continue;	// Line noise before the reply
		}
		frame[received++] = b;
		if (received == 2)
		{
			const uint8_t fn = b;
			if (fn & 0x80) expected = 5;
			else if (byteCounted(fn)) expected = 3;			// Need the byte count first
			else if (fn == FN_WRITE_SINGLE || fn == FN_WRITE_MULTIPLE) expected = 8;
			else { timedOut = false; break; }				// Unknown function: can't size it
		}
		else if (received == 3 && byteCounted(frame[1]))
		{
			expected = 3 + static_cast<size_t>(b) + 2;
			if (expected > MAX_ADU)
			{
				LOGF("RTU: reply claims %u bytes", static_cast<unsigned>(expected));
				break;
			}
		}
	}
	dump(false, frame, received);
	_lastFinished = millis();

	if (received == 0)
	{
		return failAndDrain(ModbusResult::noResponse);
	}
	if (received < expected)
	{
		return failAndDrain(timedOut ? ModbusResult::tooShort : ModbusResult::badCrc);
	}
	const uint16_t calculated = crc16(frame, received - 2);
	if (frame[received - 2] != (calculated & 0xFF) || frame[received - 1] != (calculated >> 8))
	{
		return failAndDrain(ModbusResult::badCrc);
	}
	if ((frame[1] & 0x7F) != request[0])
	{
		LOGF("RTU: reply is for function %u, not %u - discarded", frame[1] & 0x7F, request[0]);
		return failAndDrain(ModbusResult::badCrc);		// A late reply to an earlier request
	}

	replyLength = received - 3;		// Drop slave id and CRC
	memcpy(reply, &frame[1], replyLength);
	return (reply[0] & 0x80) ? ModbusResult::exception : ModbusResult::ok;
}
