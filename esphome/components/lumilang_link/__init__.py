"""Makes a LumiLang screen a panel of the LumiLang integration in Home Assistant, over ESPHome's own connection: no broker
and no sign-in. Used through the package `esphome/home-assistant.yaml`. No released version of the integration knows this
connection yet."""

import esphome.codegen as cg
from esphome.components.api import CONF_CUSTOM_SERVICES, CONF_HOMEASSISTANT_SERVICES
from esphome.components.lumilang import LumiLang
import esphome.config_validation as cv
from esphome.const import CONF_ENCRYPTION, CONF_ID
import esphome.final_validate as fv

DEPENDENCIES = ["api", "lumilang"]
AUTO_LOAD = ["hmac_sha256", "json"]
CONF_SCREEN_ID = "screen_id"

LumiLangLink = cg.esphome_ns.namespace("lumilang_link").class_("LumiLangLink", cg.Component)

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(LumiLangLink),
        cv.GenerateID(CONF_SCREEN_ID): cv.use_id(LumiLang),
    }
).extend(cv.COMPONENT_SCHEMA)


def _final_validate(config):
    api = fv.full_config.get()["api"]
    if CONF_ENCRYPTION not in api:
        raise cv.Invalid("The screen and Home Assistant sign what they send with the API key. Add under api: encryption: key: <your key>")
    for option in (CONF_CUSTOM_SERVICES, CONF_HOMEASSISTANT_SERVICES):
        if not api[option]:
            raise cv.Invalid(f"Add under api: {option}: true")


FINAL_VALIDATE_SCHEMA = _final_validate


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID], await cg.get_variable(config[CONF_SCREEN_ID]))
    await cg.register_component(var, config)
