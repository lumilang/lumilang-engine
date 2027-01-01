# idf.py -DQEMU=1 builds for Espressif's emulator, whose display needs no wires; without it, for the board.
if(QEMU)
    set(display "display_qemu.c")
else()
    set(display "display_cyd.c")
endif()
idf_component_register(SRCS "main.c" "receive.c" ${display} EMBED_TXTFILES "hello.lumi.json"
                       PRIV_REQUIRES lumilang lvgl esp_timer esp_lcd esp_driver_spi esp_driver_gpio esp_driver_uart nvs_flash
                                     esp_lcd_ili9341 esp_lcd_touch_xpt2046 esp_lcd_qemu_rgb)
