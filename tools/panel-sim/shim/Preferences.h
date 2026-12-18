// Host shim of ESP32 Preferences (NVS): an in-memory map, so the real Settings.cpp runs unchanged.
#pragma once
#include <Arduino.h>
#include <map>
#include <string>

class Preferences
{
public:
	bool begin(const char*, bool = false) { return true; }
	void end() {}
	uint16_t getUShort(const char* k, uint16_t d = 0) { return static_cast<uint16_t>(get(k, d)); }
	uint8_t getUChar(const char* k, uint8_t d = 0) { return static_cast<uint8_t>(get(k, d)); }
	bool getBool(const char* k, bool d = false) { return get(k, d) != 0; }
	size_t putUShort(const char* k, uint16_t v) { _v[k] = v; return 2; }
	size_t putUChar(const char* k, uint8_t v) { _v[k] = v; return 1; }
	size_t putBool(const char* k, bool v) { _v[k] = v; return 1; }
private:
	long get(const char* k, long d) { auto it = _v.find(k); return it == _v.end() ? d : it->second; }
	std::map<std::string, long> _v;
};
