/* One line on the serial cable is one design (send.py makes it one line), kept in ESP-IDF's settings storage, NVS. */
#include "receive.h"

#include <string.h>
#include "driver/uart.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

#define PORT         CONFIG_ESP_CONSOLE_UART_NUM
#define DESIGN_BYTES 8192   /* the 24 KB of NVS hold the old design and the new one while it is written */

static const char *TAG = "receive";
static char s_design[DESIGN_BYTES];
static size_t s_length;
static nvs_handle_t s_storage;

void receive_start(void)
{
    esp_err_t error = nvs_flash_init();
    if (error == ESP_ERR_NVS_NO_FREE_PAGES || error == ESP_ERR_NVS_NEW_VERSION_FOUND) {   /* left by another program: full, or newer */
        ESP_LOGW(TAG, "erasing the settings another program left on this board");
        ESP_ERROR_CHECK(nvs_flash_erase());
        error = nvs_flash_init();
    }
    ESP_ERROR_CHECK(error);
    ESP_ERROR_CHECK(nvs_open("lumilang", NVS_READWRITE, &s_storage));
    ESP_ERROR_CHECK(uart_driver_install(PORT, 4096, 0, 0, NULL, 0));   /* 4096: what arrives while a screen is drawn */
}

const char *design_received(void)
{
    char byte;
    while (uart_read_bytes(PORT, &byte, 1, 0) == 1) {
        if (byte != '\n') {
            if (s_length < DESIGN_BYTES) s_design[s_length] = byte;
            s_length++;
            continue;
        }
        size_t length = s_length;
        s_length = 0;
        if (length >= DESIGN_BYTES) {
            ESP_LOGE(TAG, "design refused: its %u bytes do not fit in %u", (unsigned) length, DESIGN_BYTES - 1);
            continue;
        }
        s_design[length] = '\0';
        if (s_design[0] == '{') return s_design;
    }
    return NULL;
}

const char *design_kept(void)
{
    size_t length = DESIGN_BYTES;
    return nvs_get_blob(s_storage, "design", s_design, &length) == ESP_OK ? s_design : NULL;
}

bool design_keep(const char *design)
{
    esp_err_t error = design ? nvs_set_blob(s_storage, "design", design, strlen(design) + 1) : nvs_erase_key(s_storage, "design");
    if (error == ESP_OK) error = nvs_commit(s_storage);
    if (error == ESP_OK || error == ESP_ERR_NVS_NOT_FOUND) return true;
    ESP_LOGE(TAG, "the settings storage did not take the change: %s", esp_err_to_name(error));
    return false;
}
