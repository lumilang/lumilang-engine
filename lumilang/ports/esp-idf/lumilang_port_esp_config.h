#pragma once
/* The ESP-IDF port's macros (LUMILANG_PORT_CONFIG): ESP_LOGx itself, so a device log line keeps its bytes. @req FMT-12 */
#include "esp_log.h"

#define LUMILANG_LOG(letter, tag, format, ...) ESP_LOG##letter(tag, format, ##__VA_ARGS__)
#define LUMILANG_LOG_NUMBERED 1
