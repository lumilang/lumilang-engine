"""LumiLang as an ESPHome component: draws a design (one JSON file) on any ESPHome display. ESPHome keeps the display,
the touchscreen, the network and updates; the engine itself is an ESP-IDF component in the same checkout, so `ref:` in the
YAML is the one version of both."""

import json
import logging
from pathlib import Path

from esphome import automation
import esphome.codegen as cg
from esphome.components import display, sensor, touchscreen
from esphome.components import time as time_
from esphome.components.const import BYTE_ORDER_BIG
from esphome.components.esp32 import add_idf_component, add_idf_sdkconfig_option
from esphome.components.internal_temperature.sensor import InternalTemperatureSensor
from esphome.components.touchscreen import CONF_TOUCHSCREEN_ID
import esphome.config_validation as cv
from esphome.const import (
    CONF_DISPLAY_ID, CONF_ID, CONF_LAMBDA, CONF_NAME, CONF_ON_ERROR, CONF_ON_EVENT, CONF_TIME_ID, CONF_UPDATE_INTERVAL, CONF_VALUE,
)  # fmt: skip
from esphome.core import CORE
import esphome.final_validate as fv
from esphome.helpers import write_file_if_changed

from .parts import FONT_DOCS, ICON_SETS, NUMBER_SIZES, PARTS, TEXT_SIZES, left_out, needed, roles

_LOGGER = logging.getLogger(__name__)

ROOT = Path(__file__).resolve().parents[3]  # of the checkout that holds this file
# What LumiLang never asks of LVGL: its widgets' layouts, and drawing for colour formats no 16-bit display has.
LVGL_OFF = [
    "BUILD_EXAMPLES", "BUILD_DEMOS", "USE_THEME_DEFAULT", "USE_THEME_SIMPLE", "USE_THEME_MONO", "USE_FLEX", "USE_GRID", "USE_OBSERVER",
    "USE_LIST", "USE_MENU", "USE_MSGBOX", "USE_TABVIEW", "USE_WIN", "USE_CALENDAR", "USE_TILEVIEW", "USE_DROPDOWN",
    "DRAW_SW_SUPPORT_RGB888", "DRAW_SW_SUPPORT_XRGB8888", "DRAW_SW_SUPPORT_L8", "DRAW_SW_SUPPORT_AL88", "DRAW_SW_SUPPORT_I1", "DRAW_SW_SUPPORT_RGB565_SWAPPED",
]  # fmt: skip
STACK = 16384  # LumiLang draws on ESPHome's loop task

CONF_BATTERY = "battery"
CONF_CHIP_TEMPERATURE = "chip_temperature"
CONF_DESIGN = "design"
CONF_DESIGNS = "designs"
CONF_DIAGONAL = "diagonal"
CONF_EVENT = "event"
CONF_EXCLUDE = "exclude"
CONF_FONTS = "fonts"
CONF_ICONS = "icons"
CONF_INCLUDE = "include"
CONF_KEEP = "keep"
CONF_NUMBERS = "numbers"
CONF_PARTS = "parts"
CONF_TEXT = "text"
CONF_VALUES = "values"

DEPENDENCIES = ["display", "esp32"]
AUTO_LOAD = ["json", "touchscreen"]
CONFLICTS_WITH = ["lvgl"]  # one LVGL per program, and LumiLang draws the whole display

Value = cg.esphome_ns.namespace("lumilang").struct("Value")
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


def _needs(config, name):
    """What a design needs that is left out, what to change in the YAML about it, and where it is described."""
    if name == CONF_ICONS:
        return f"an icon, which this program leaves out: write `icons: [outline]` under lumilang: ({FONT_DOCS})"
    if CONF_INCLUDE in config[CONF_PARTS]:
        change = f"add `{name}` to `include`"
    else:
        named = " and ".join(f"`{other}`" for other in (name, *PARTS[name].needs) if other in config[CONF_PARTS][CONF_EXCLUDE])
        change = f"take {named} out of `exclude`"
    return f"{PARTS[name].what}, which this program leaves out: {change} under lumilang: parts: ({PARTS[name].docs})"


def _designs_fit(config):
    """A design in the YAML that needs what the same YAML leaves out is found here, not on the device."""
    out = left_out(config[CONF_PARTS])
    for name, path in config[CONF_DESIGNS].items():
        design = read_design(path)
        missing = needed(design) & out
        missing = sorted(missing - {around for part in missing for around in PARTS[part].needs})  # 3d names them
        if not config[CONF_ICONS] and {"icon", "icon-fill"} & roles(design):
            missing.append(CONF_ICONS)
        if missing:
            needs = ", and ".join(_needs(config, part) for part in missing)
            raise cv.Invalid(f"The design `{name}` needs {needs}", path=[CONF_DESIGNS, name])
    return config


def _computed(value):
    """A value the YAML computes: {lambda: "return ...;", update_interval: 10s}."""
    every = cv.All(cv.positive_not_null_time_period, cv.positive_time_period_milliseconds)
    return cv.Schema({cv.Required(CONF_LAMBDA): cv.returning_lambda, cv.Optional(CONF_UPDATE_INTERVAL, default="1s"): every})(value)


def _value(value):
    return _computed(value) if isinstance(value, dict) else cv.use_id(cg.EntityBase)(value)


def _sizes(known):
    return cv.All(cv.ensure_list(cv.one_of(*known, int=True)), cv.Unique())


CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(LumiLang),
        cv.GenerateID(CONF_DISPLAY_ID): cv.use_id(display.Display),
        cv.Optional(CONF_TOUCHSCREEN_ID): cv.use_id(touchscreen.Touchscreen),
        cv.Required(CONF_DIAGONAL): cv.float_range(min=0.5, max=32),  # inches: a design gives its sizes in millimetres
        cv.Required(CONF_DESIGNS): cv.All(cv.Schema({cv.valid_name: design_file}), cv.Length(min=1)),  # the first is shown
        # A smaller program: what is left out of these three. A key not given keeps all of it.
        cv.Optional(CONF_FONTS, default={}): cv.Schema(
            {
                cv.Optional(CONF_TEXT, default=list(TEXT_SIZES)): _sizes(TEXT_SIZES),
                cv.Optional(CONF_NUMBERS, default=list(NUMBER_SIZES)): _sizes(NUMBER_SIZES),
            }
        ),
        cv.Optional(CONF_ICONS, default=list(ICON_SETS)): cv.Any(cv.All(cv.one_of("none", lower=True), lambda _: []), cv.ensure_list(cv.one_of(*ICON_SETS, lower=True))),
        cv.Optional(CONF_PARTS, default={CONF_EXCLUDE: []}): cv.All(
            cv.Schema({cv.Optional(key): cv.ensure_list(cv.one_of(*PARTS, lower=True)) for key in (CONF_EXCLUDE, CONF_INCLUDE)}),
            cv.has_exactly_one_key(CONF_EXCLUDE, CONF_INCLUDE),
        ),
        cv.Optional(CONF_KEEP, default=True): cv.boolean,
        cv.Optional(CONF_VALUES, default={}): cv.Schema({cv.valid_name: _value}),
        # Where the values come from that a design has without being given them (g.time.*, g.batt.*, g.sys.*).
        cv.OnlyWith(CONF_TIME_ID, "time"): cv.use_id(time_.RealTimeClock),
        cv.Optional(CONF_BATTERY): cv.use_id(sensor.Sensor),  # percent
        cv.OnlyWith(CONF_CHIP_TEMPERATURE, "internal_temperature"): cv.use_id(InternalTemperatureSensor),
        cv.Optional(CONF_ON_EVENT): automation.validate_automation({cv.Optional(CONF_EVENT): cv.string_strict}),
        cv.Optional(CONF_ON_ERROR): automation.validate_automation(),
    }
).extend(cv.COMPONENT_SCHEMA)
CONFIG_SCHEMA = cv.All(CONFIG_SCHEMA, _designs_fit)


def _final_validate(config):
    if not (ROOT / "idf_component.yml").exists():
        raise cv.Invalid(f"lumilang needs the whole lumilang-engine repository, not a copy of this folder: {ROOT} has no engine")
    if fv.full_config.get()["esp32"]["framework"]["advanced"]["loop_task_stack_size"] < STACK:
        raise cv.Invalid(f"lumilang needs more stack. Add under esp32: framework: advanced: loop_task_stack_size: {STACK}")
    if display.get_display_metadata(config[CONF_DISPLAY_ID]).has_writer:
        raise cv.Invalid("lumilang draws the whole display: remove lambda, pages, show_test_card and auto_clear_enabled from it")


FINAL_VALIDATE_SCHEMA = _final_validate


def leave_out(config, used):
    """Tells the engine's build what this program does without, and the person what that saves; returns the parts."""
    out = left_out(config[CONF_PARTS])
    flags = [flag for name in sorted(out) for flag in PARTS[name].flags.split()]
    flags += [icons.flag for name, icons in ICON_SETS.items() if name not in config[CONF_ICONS]]
    kept = {12, *config[CONF_FONTS][CONF_TEXT], *config[CONF_FONTS][CONF_NUMBERS]}
    for size, font in sorted({**TEXT_SIZES, **NUMBER_SIZES}.items()):
        if size not in kept:
            flags.append(font.flag)
            _LOGGER.info("lumilang: size %d is left out (saves %d KB), size %d draws its text", size, font.saves, max(other for other in kept if other < size))
    for name, part in PARTS.items():
        if name in out:
            if gone_with := [f"`{other}`" for other in part.needs if other in out]:
                _LOGGER.info("lumilang: without %-10s # needs %s, and its saving is counted there", name, " and ".join(gone_with))
            else:
                _LOGGER.info("lumilang: without %-10s # saves %d KB", name, part.saves)
        elif name not in used:
            _LOGGER.info("lumilang: with    %-10s # no design here uses it, `parts: {exclude: [%s]}` would save %d KB", name, name, part.saves)
    for name, icons in ICON_SETS.items():
        if name not in config[CONF_ICONS]:
            _LOGGER.info("lumilang: without %s icons # saves %d KB", name, icons.saves)
    if "OVERSCROLL" in flags:  # a switch of its own
        flags.remove("OVERSCROLL")
        add_idf_sdkconfig_option("CONFIG_LUMILANG_OVERSCROLL", False)
    words = [f"LUMILANG_{flag}=0" for flag in sorted(flags)]
    if not config[CONF_ICONS]:
        words.append("LUMILANG_ICON_REFUSE=1")
    if words:
        add_idf_sdkconfig_option("CONFIG_LUMILANG_PARTS", " ".join(words))
    return out


def paint_beside_type(part, own):
    """Whether a design writes colours or fonts on a node itself: the form for people, which a tool turns into the engine's."""
    if isinstance(part, dict) and isinstance(kind := part.get("type"), str) and {"color", "background-color", "font"} & part.keys():
        if "." not in kind and kind not in own:  # a component of the design takes any name as its parameter
            return True
    return isinstance(part, (dict, list)) and any(paint_beside_type(inner, own) for inner in (part.values() if isinstance(part, dict) else part))


async def give_globals(var, config, designs):
    """The values every LumiLang device gives its designs by itself."""
    declared = {key for design in designs for key in design.get("globals", {})}
    for name, key, setter, missing in (
        ("g.time.", CONF_TIME_ID, var.set_clock, "a `time:` component, such as `time: [{platform: homeassistant}]`"),
        ("g.batt.", CONF_BATTERY, var.set_battery, "`battery:` under lumilang: with the id of a sensor in percent"),
        ("g.sys.temp", CONF_CHIP_TEMPERATURE, var.set_chip_temperature, "a sensor with `platform: internal_temperature`"),
    ):
        if key in config:
            cg.add(setter(await cg.get_variable(config[key])))
        elif any(each.startswith(name) for each in declared):
            _LOGGER.warning("lumilang: a design shows %s, which needs %s", name + "*" * name.endswith("."), missing)
    if "g.sys.cpu" in declared:
        add_idf_sdkconfig_option("CONFIG_FREERTOS_GENERATE_RUN_TIME_STATS", True)


def add_engine():
    """The checkout's engine as a component called lumilang: ESP-IDF names a local one after its folder, and a checkout's is a hash."""
    folder = CORE.relative_build_path("lumilang")
    write_file_if_changed(folder / "CMakeLists.txt", f'include("{ROOT.as_posix()}/CMakeLists.txt")\n')
    write_file_if_changed(folder / "Kconfig", f'source "{ROOT.as_posix()}/Kconfig"\n')
    write_file_if_changed(folder / "idf_component.yml", (ROOT / "idf_component.yml").read_text())
    add_idf_component(name="lumilang", path=str(folder))


def lvgl_pool():
    """LVGL's pool: 64 KB in PSRAM where the YAML has `psram:`, else 20 KB of internal RAM; a size set in sdkconfig_options stays."""
    psram = "psram" in CORE.config
    if psram:
        add_idf_sdkconfig_option("CONFIG_LUMILANG_LV_POOL_PSRAM", True)
    own = CORE.config["esp32"]["framework"].get("sdkconfig_options", {})
    if not {"CONFIG_LV_MEM_SIZE", "CONFIG_LV_MEM_SIZE_KILOBYTES"} & own.keys():
        add_idf_sdkconfig_option("CONFIG_LV_MEM_SIZE", 65536 if psram else 20480)


async def to_code(config):
    add_engine()
    lvgl_pool()
    add_idf_sdkconfig_option("CONFIG_LUMILANG_EPAPER", False)
    add_idf_sdkconfig_option("CONFIG_LV_USE_CUSTOM_FONT_DEFAULT", True)
    for option in LVGL_OFF:
        add_idf_sdkconfig_option(f"CONFIG_LV_{option}", False)

    designs = {name: read_design(path) for name, path in config[CONF_DESIGNS].items()}
    for name, design in designs.items():
        if paint_beside_type(design, design.get("components", {})):
            _LOGGER.warning('lumilang: `%s` writes colours or fonts beside "type" and will lose them: the engine reads them inside "style"', name)
    out = leave_out(config, set().union(*map(needed, designs.values())))

    swap = display.get_display_metadata(config[CONF_DISPLAY_ID]).byte_order == BYTE_ORDER_BIG
    screen = await cg.get_variable(config[CONF_DISPLAY_ID])
    var = cg.new_Pvariable(config[CONF_ID], screen, swap, config[CONF_DIAGONAL], config[CONF_KEEP])
    await cg.register_component(var, config)
    for name in sorted(out):
        for refused in PARTS[name].refused.split():
            cg.add(var.add_left_out(refused, _needs(config, name)))
    if not config[CONF_ICONS]:
        cg.add(var.add_left_out("part:icons", _needs(config, CONF_ICONS)))
    for name, design in designs.items():
        cg.add(var.add_design(name, json.dumps(design, separators=(",", ":"), ensure_ascii=False)))
    if touch_id := config.get(CONF_TOUCHSCREEN_ID):
        touch = await cg.get_variable(touch_id)
        cg.add(touch.register_listener(var))
    for name, source in config[CONF_VALUES].items():
        if isinstance(source, dict):
            cg.add(var.compute(name, source[CONF_UPDATE_INTERVAL], await cg.process_lambda(source[CONF_LAMBDA], [], capture="")))
        else:
            cg.add(var.tie(name, await cg.get_variable(source)))
    await give_globals(var, config, designs.values())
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
    automation.ApplyCall("set({}, {})", ((CONF_NAME, cg.std_string), (CONF_VALUE, Value))),
)
