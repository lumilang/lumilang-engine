"""The display of Espressif's emulator as an ESPHome display. For trying a design
without a board; no board needs it."""

import esphome.codegen as cg
from esphome.components import display
from esphome.components.esp32 import add_idf_component
import esphome.config_validation as cv
from esphome.const import CONF_DIMENSIONS, CONF_ID

QemuPanel = cg.esphome_ns.namespace("qemu_panel").class_("QemuPanel", display.Display)

CONFIG_SCHEMA = display.FULL_DISPLAY_SCHEMA.extend(
    {cv.GenerateID(): cv.declare_id(QemuPanel), cv.Required(CONF_DIMENSIONS): cv.dimensions}
)


async def to_code(config):
    add_idf_component(name="espressif/esp_lcd_qemu_rgb", ref="1.0.2")
    var = cg.new_Pvariable(config[CONF_ID], *config[CONF_DIMENSIONS])
    await display.register_display(var, config)
