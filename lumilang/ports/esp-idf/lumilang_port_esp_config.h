#pragma once
/* The ESP-IDF port's macros (LUMILANG_PORT_CONFIG): the log level ESP_LOGx compiles in; lumilang_port_log() prints the line. @req FMT-12 */
#include "esp_log.h"

#define LUMILANG_LOG_MAX_LEVEL LOG_LOCAL_LEVEL
#ifndef LUMILANG_LOG_NUMBERED   /* 1: a message's number, which tools/lumilanglog.py reads back; 0: its words (LUMILANG_STANDALONE) */
#define LUMILANG_LOG_NUMBERED 1
#endif
#define LUMILANG_TEST_COUNTERS 0   /* no reader of a test counter is linked into a board image */
