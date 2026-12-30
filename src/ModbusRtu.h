/*
ModbusRtu.h - Modbus RTU master over RS485 (ESP32 UART2 + MAX3485/MAX485 or auto-direction module).

Works in PDUs (function code + data): the slave id and CRC are added and checked here.  That
lets the Modbus TCP gateway pass requests and replies through without understanding them.

Pacing: AlphaESS's V1.23 document asks for more than 300ms between commands.  Many systems
(e.g. a SMILE-B3) don't need it, so it's configurable (RS485_MIN_COMMAND_INTERVAL_MS, off by default,
or setMinInterval at run time).  Separately, every request waits for the line to have been quiet for
3.5 characters (Modbus RTU's frame gap), throwing away anything that arrives meanwhile.

Reply timeout: how long to wait for each byte of a reply, RS485_BYTE_TIMEOUT_MS unless changed with
setReplyTimeout (a Sofar ME3000SP takes up to ~1.1 s to answer function 04, so SofarRTU2TCP raises
it for those reads only).
*/
#pragma once

#include <Arduino.h>
#include <HardwareSerial.h>

enum class ModbusResult : uint8_t
{
	ok,				// Normal reply
	exception,		// Inverter answered with a Modbus exception
	noResponse,		// Nothing came back
	tooShort,		// Reply stopped part way
	badCrc,			// Reply failed its checksum, or was malformed
	invalid,		// We refused to send it (bad request)
};

const char* modbusResultName(ModbusResult r);		// e.g. "noResponse" (logs)
const char* modbusResultShort(ModbusResult r);		// e.g. "NO-RSP" (display)

class ModbusRtu
{
public:
	static constexpr size_t MAX_ADU = 256;			// Modbus RTU maximum
	static constexpr size_t MAX_PDU = MAX_ADU - 3;	// minus slave id and CRC

	ModbusRtu();
	void begin(uint32_t baudRate, uint8_t slaveId);
	void setBaudRate(uint32_t baudRate);
	uint32_t baudRate() const { return _baudRate; }
	void setMinInterval(uint32_t ms) { _minIntervalMs = ms; }	// Gap between commands; 0 = none
	uint32_t minInterval() const { return _minIntervalMs; }
	void setReplyTimeout(uint32_t ms) { _replyTimeoutMs = ms; }	// Wait for each reply byte
	uint32_t replyTimeout() const { return _replyTimeoutMs; }

	// Send a request PDU and receive the reply PDU (function code + data, or fn|0x80 + code).
	// reply must hold MAX_PDU bytes: a late reply to an earlier, bigger read can arrive instead.
	ModbusResult transact(const uint8_t* request, size_t requestLength, uint8_t* reply, size_t& replyLength);

	static uint16_t crc16(const uint8_t* data, size_t length);

private:
	HardwareSerial _serial;
	uint32_t _baudRate = 9600;
	uint8_t _slaveId = 0x55;
	uint32_t _lastFinished = 0;		// millis() at the end of the last exchange (pacing)
	uint32_t _lastRxMicros = 0;		// micros() of the last byte received (frame gap)
	uint32_t _t35us = 4010;			// 3.5 characters at the current baud rate
	uint32_t _minIntervalMs;
	uint32_t _replyTimeoutMs;

	bool waitForByte();
	ModbusResult failAndDrain(ModbusResult r);
	void dump(bool transmit, const uint8_t* frame, size_t length);
};
