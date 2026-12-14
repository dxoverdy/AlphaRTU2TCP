/*
Net.h - WiFi and over-the-air updates.

Nothing here blocks: each call to loop() advances the connection and returns, and OTA is
serviced in every state so a new build can always be sent.
*/
#pragma once

#include <Arduino.h>
#include <WiFi.h>

namespace net
{
	void begin();
	void loop();
	void serviceOta();		// Safe to call from inside long-running work
	bool wifiConnected();
	bool otaInProgress();
}
