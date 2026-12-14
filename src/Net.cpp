#include "Net.h"

#include <ArduinoOTA.h>

#include "config.h"
#include "secrets.h"
#include "Display.h"
#include "Log.h"

namespace
{
	constexpr uint32_t WIFI_REBEGIN_MS = 30000;

	bool otaStarted = false;
	bool otaActive = false;
	bool wasConnected = false;
	uint32_t lostAt = 0;
	uint32_t lastBegin = 0;

	void startOta()
	{
		ArduinoOTA.setHostname(DEVICE_NAME);	// Also starts mDNS as <DEVICE_NAME>.local
		ArduinoOTA.setPassword(OTA_PASSWORD);
		ArduinoOTA.setRebootOnSuccess(true);
		ArduinoOTA.onStart([]() {
			otaActive = true;
			LOGF("OTA update starting");
			display::showOta("Receiving...", 0);
		});
		ArduinoOTA.onProgress([](unsigned int done, unsigned int total) {
			static int lastPercent = -1;
			const int percent = total ? static_cast<int>((done * 100ULL) / total) : 0;
			if (percent != lastPercent && percent % 5 == 0)
			{
				lastPercent = percent;
				display::showOta("Receiving...", percent);
			}
		});
		ArduinoOTA.onEnd([]() { display::showOta("Done - rebooting", 100); });
		ArduinoOTA.onError([](ota_error_t error) {
			otaActive = false;
			const char* reason = error == OTA_AUTH_ERROR ? "Auth failed" : error == OTA_BEGIN_ERROR ? "Begin failed"
							   : error == OTA_CONNECT_ERROR ? "Connect failed" : error == OTA_RECEIVE_ERROR ? "Receive failed"
							   : error == OTA_END_ERROR ? "End failed" : "Unknown error";
			LOGF("OTA error: %s", reason);
			display::showOta(reason, -1);
		});
		ArduinoOTA.begin();
		otaStarted = true;
		LOGF("OTA ready: %s.local", DEVICE_NAME);
	}
}

namespace net
{
	void begin()
	{
		// The hostname must be set before the station interface starts.
		WiFi.setHostname(DEVICE_NAME);
		WiFi.mode(WIFI_STA);
		WiFi.setSleep(false);
		WiFi.setAutoReconnect(true);
		WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
		lastBegin = lostAt = millis();
		LOGF("WiFi: connecting to %s as %s", WIFI_SSID, DEVICE_NAME);
	}

	void loop()
	{
		const bool connected = WiFi.status() == WL_CONNECTED;
		const uint32_t now = millis();

		if (connected && !wasConnected)
		{
			LOGF("WiFi connected, IP %s, RSSI %d", WiFi.localIP().toString().c_str(), WiFi.RSSI());
			if (!otaStarted)
			{
				startOta();
			}
		}
		else if (!connected && wasConnected)
		{
			LOGF("WiFi lost");
			lostAt = now;
		}
		wasConnected = connected;

		if (!connected)
		{
			if (now - lastBegin >= WIFI_REBEGIN_MS)
			{
				lastBegin = now;
				WiFi.disconnect();
				WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
			}
			if (WIFI_DOWN_RESTART_MINUTES > 0 && now - lostAt >= WIFI_DOWN_RESTART_MINUTES * 60000UL)
			{
				LOGF("WiFi down for %lu minutes - restarting", static_cast<unsigned long>(WIFI_DOWN_RESTART_MINUTES));
				ESP.restart();
			}
		}
		serviceOta();
	}

	void serviceOta()
	{
		if (otaStarted)
		{
			ArduinoOTA.handle();
		}
	}

	bool wifiConnected() { return WiFi.status() == WL_CONNECTED; }
	bool otaInProgress() { return otaActive; }
}
