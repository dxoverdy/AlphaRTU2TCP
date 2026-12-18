/*
ModbusRtu.h - Modbus RTU master over RS485 (ESP32 UART2 + MAX3485/MAX485 or auto-direction module).

Works in PDUs (function code + data): the slave id and CRC are added and checked here.  That
lets the Modbus TCP gateway pass requests and replies through without understanding them.

Pacing: AlphaESS's V1.23 document asks for more than 300ms between commands.  Many systems
(e.g. a SMILE-B3) don't need it, so it's configurable (RS485_MIN_COMMAND_INTERVAL_MS) and off by default.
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

	// Send a request PDU and receive the reply PDU (function code + data, or fn|0x80 + code).
	ModbusResult transact(const uint8_t* request, size_t requestLength, uint8_t* reply, size_t& replyLength);

	static uint16_t crc16(const uint8_t* data, size_t length);

private:
	HardwareSerial _serial;
	uint32_t _baudRate = 9600;
	uint8_t _slaveId = 0x55;
	uint32_t _lastFinished = 0;

	bool waitForByte();
	ModbusResult failAndDrain(ModbusResult r);
	void dump(bool transmit, const uint8_t* frame, size_t length);
};
