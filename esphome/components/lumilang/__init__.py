"""LumiLang as an ESPHome component: draws a design (one JSON file) on any ESPHome display. ESPHome keeps the display,
the touchscreen, the network and updates; the engine itself comes as an ESP-IDF component from the same repository."""

import json

from esphome import automation
import esphome.codegen as cg
from esphome.components import display, touchscreen
from esphome.components.const import BYTE_ORDER_BIG
from esphome.components.esp32 import add_idf_component, add_idf_sdkconfig_option
from esphome.components.touchscreen import CONF_TOUCHSCREEN_ID
import esphome.config_validation as cv
from esphome.const import CONF_DISPLAY_ID, CONF_ID, CONF_NAME, CONF_ON_ERROR, CONF_ON_EVENT, CONF_VALUE
from esphome.core import CORE
import esphome.final_validate as fv

ENGINE = "https://github.com/lumilang/lumilang-engine.git"
ENGINE_REF = "e40084c7f875d817c4e773c748fd9ce0df9fd734"
STACK = 16384  # LumiLang draws on ESPHome's loop task

CONF_DESIGN = "design"
CONF_DESIGNS = "designs"
CONF_DIAGONAL = "diagonal"
CONF_EVENT = "event"
CONF_KEEP = "keep"
CONF_VALUES = "values"

DEPENDENCIES = ["display", "esp32"]
AUTO_LOAD = ["json", "touchscreen"]
CONFLICTS_WITH = ["lvgl"]  # one LVGL per program, and LumiLang draws the whole display

LumiLang = cg.esphome_ns.namespace("lumilang").class_("LumiLang", cg.Component)


def read_design(path):
    return json.loads(CORE.relative_config_path(path).read_text(encoding="utf-8"))


def design_file(value):
    value = str(cv.file_(value))
    try:
        design = read_design(value)
    except ValueError as error:
        raise cv.Invalid(f"{value} is not JSON: {error}") from error
    if not isinstance(design, dict) or "lumilang" not in design:
        raise cv.Invalid(f"{value} is not a LumiLang design")
    return value


CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(LumiLang),
        cv.GenerateID(CONF_DISPLAY_ID): cv.use_id(display.Display),
        cv.Optional(CONF_TOUCHSCREEN_ID): cv.use_id(touchscreen.Touchscreen),
        cv.Required(CONF_DIAGONAL): cv.float_range(min=0.5, max=32),  # inches: a design gives its sizes in millimetres
        cv.Required(CONF_DESIGNS): cv.All(cv.Schema({cv.valid_name: design_file}), cv.Length(min=1)),  # the first is shown
        cv.Optional(CONF_KEEP, default=True): cv.boolean,
        cv.Optional(CONF_VALUES, default={}): cv.Schema({cv.valid_name: cv.use_id(cg.EntityBase)}),
        cv.Optional(CONF_ON_EVENT): automation.validate_automation({cv.Optional(CONF_EVENT): cv.string_strict}),
        cv.Optional(CONF_ON_ERROR): automation.validate_automation(),
    }
).extend(cv.COMPONENT_SCHEMA)


def _final_validate(config):
    if fv.full_config.get()["esp32"]["framework"]["advanced"]["loop_task_stack_size"] < STACK:
        raise cv.Invalid(f"lumilang needs more stack. Add under esp32: framework: advanced: loop_task_stack_size: {STACK}")
    if display.get_display_metadata(config[CONF_DISPLAY_ID]).has_writer:
        raise cv.Invalid("lumilang draws the whole display: remove lambda, pages, show_test_card and auto_clear_enabled from it")


FINAL_VALIDATE_SCHEMA = _final_validate


async def to_code(config):
    add_idf_component(name="lumilang", repo=ENGINE, ref=ENGINE_REF)
    for option in ("BUILD_EXAMPLES", "BUILD_DEMOS", "USE_THEME_DEFAULT", "USE_THEME_SIMPLE", "USE_THEME_MONO"):
        add_idf_sdkconfig_option(f"CONFIG_LV_{option}", False)

    swap = display.get_display_metadata(config[CONF_DISPLAY_ID]).byte_order == BYTE_ORDER_BIG
    screen = await cg.get_variable(config[CONF_DISPLAY_ID])
    var = cg.new_Pvariable(config[CONF_ID], screen, swap, config[CONF_DIAGONAL], config[CONF_KEEP])
    await cg.register_component(var, config)
    for name, path in config[CONF_DESIGNS].items():
        cg.add(var.add_design(name, json.dumps(read_design(path), separators=(",", ":"), ensure_ascii=False)))
    if touch_id := config.get(CONF_TOUCHSCREEN_ID):
        touch = await cg.get_variable(touch_id)
        cg.add(touch.register_listener(var))
    for name, entity_id in config[CONF_VALUES].items():
        cg.add(var.tie(name, await cg.get_variable(entity_id)))
    for conf in config.get(CONF_ON_EVENT, []):
        only = conf.get(CONF_EVENT)
        args = [(cg.std_string, "event"), (cg.std_string, "key"), (cg.float_, "value")]  # key: the value a slider set
        when = f"event == {cg.safe_exp(only)}" if only else None
        await automation.build_callback_automation(var, "add_on_event_callback", args, conf, when=when)
    for conf in config.get(CONF_ON_ERROR, []):
        await automation.build_callback_automation(var, "add_on_error_callback", [(cg.std_string, "error")], conf)


def _one_text(key):
    return cv.maybe_simple_value({cv.GenerateID(): cv.use_id(LumiLang), cv.Required(key): cv.templatable(cv.string)}, key=key)


# lumilang.show: other            one of `designs`
automation.register_apply_action("lumilang.show", _one_text(CONF_NAME), automation.ApplyField(CONF_NAME, "show", cg.std_string))
# lumilang.load: !lambda ...      a design that arrived as text
automation.register_apply_action("lumilang.load", _one_text(CONF_DESIGN), automation.ApplyField(CONF_DESIGN, "load", cg.std_string))
# lumilang.set: {name: temp, value: 21.5}
automation.register_apply_action(
    "lumilang.set",
    cv.Schema(
        {
            cv.GenerateID(): cv.use_id(LumiLang),
            cv.Required(CONF_NAME): cv.valid_name,
            cv.Required(CONF_VALUE): cv.templatable(cv.Any(cv.float_, cv.boolean, cv.string_strict)),
        }
    ),
    automation.ApplyCall("set({}, {})", ((CONF_NAME, cg.std_string), (CONF_VALUE, "auto"))),
)
