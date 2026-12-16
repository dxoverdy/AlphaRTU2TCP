/*
Log.h - serial diagnostics.

Replaces the old pattern of sprintf() into a shared 100-byte buffer followed by Serial.println(),
which overflowed whenever a message (e.g. a long hostname) was bigger than the buffer.
Serial.printf formats into its own appropriately sized buffer.
*/
#pragma once

#include <Arduino.h>
#include "config.h"
#include "NetLog.h"		// logPrintf: serial + network log

#ifdef RTU_DEBUG
#define LOGF(fmt, ...) logPrintf(fmt "\r\n", ##__VA_ARGS__)
#else
#define LOGF(fmt, ...) do {} while (0)
#endif

#ifdef RTU_DEBUG_LEVEL2
#define LOGF2(fmt, ...) logPrintf(fmt "\r\n", ##__VA_ARGS__)
#else
#define LOGF2(fmt, ...) do {} while (0)
#endif
