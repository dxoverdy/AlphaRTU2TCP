/*
WebPanel.h - the front panel in a web browser, plus a small JSON API.

http://<DEVICE_NAME>.local/ (or the IP address) shows the live OLED screen with the seven buttons;
presses go through exactly the same code as the real keys, so it is the real menu.  The same
server answers:

	GET  /api/screen      the 128x64 screen buffer (1024 bytes, 8-row strips, one byte per column);
	                      header X-Awake: 1/0, X-Frame: a number that changes when the screen does
	POST /api/key?k=up    press a key: up down left right mid set back
	GET  /api/status      JSON: firmware, uptime, starts by cause, WiFi, inverter, Ethernet, Modbus TCP
	GET  /api/settings    JSON: AlphaRTU2TCP's own settings
	POST /api/settings    change any of them (form fields, e.g. cloud=0&clockSyncHours=24);
	                      the reply says whether a restart is needed for them to apply
	POST /api/restart     restart AlphaRTU2TCP (not the inverter)

Everything needs the login: user WEB_USER, password OTA_PASSWORD (or WEB_PASSWORD) from secrets.h.
Plain HTTP - fine on a home network, never expose it to the internet.  ENABLE_WEB_PANEL in config.h.
The screen view needs the OLED fitted (it mirrors the OLED's own memory); the API doesn't.
*/
#pragma once

namespace webpanel
{
	void begin();		// After WiFi has started
	void loop();
}
