"""Pomodoro: a focus timer on the screen itself, on a tile, a card and in a popup when time is up.

The settings and the two entities Home Assistant sees are ESPHome entities of plugin.yaml; this component keeps the
timer, reads the settings and registers the tile and the card (pomodoro.cpp). register_plugin() takes the id, version,
tile memory and the screen's texts from the manifest and translations/ beside this folder.
"""
import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import binary_sensor, number, smart_display, switch, text_sensor
from esphome.const import CONF_ID

DEPENDENCIES = ["smart_display"]

CONF_FOCUS = "focus"
CONF_SHORT_BREAK = "short_break"
CONF_LONG_BREAK = "long_break"
CONF_ROUNDS = "rounds"
CONF_AUTO_START = "auto_start"
CONF_POPUP = "popup"
CONF_PHASE = "phase"
CONF_RUNNING = "running"

pomodoro_ns = cg.esphome_ns.namespace("pomodoro")
Pomodoro = pomodoro_ns.class_("Pomodoro", cg.Component)

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(Pomodoro),
        cv.Required(CONF_FOCUS): cv.use_id(number.Number),
        cv.Required(CONF_SHORT_BREAK): cv.use_id(number.Number),
        cv.Required(CONF_LONG_BREAK): cv.use_id(number.Number),
        cv.Required(CONF_ROUNDS): cv.use_id(number.Number),
        cv.Required(CONF_AUTO_START): cv.use_id(switch.Switch),
        cv.Required(CONF_POPUP): cv.use_id(switch.Switch),
        cv.Optional(CONF_PHASE): cv.use_id(text_sensor.TextSensor),
        cv.Optional(CONF_RUNNING): cv.use_id(binary_sensor.BinarySensor),
    }
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    await smart_display.register_plugin(var, __file__)
    cg.add(var.set_focus(await cg.get_variable(config[CONF_FOCUS])))
    cg.add(var.set_short_break(await cg.get_variable(config[CONF_SHORT_BREAK])))
    cg.add(var.set_long_break(await cg.get_variable(config[CONF_LONG_BREAK])))
    cg.add(var.set_rounds(await cg.get_variable(config[CONF_ROUNDS])))
    cg.add(var.set_auto_start(await cg.get_variable(config[CONF_AUTO_START])))
    cg.add(var.set_popup(await cg.get_variable(config[CONF_POPUP])))
    if CONF_PHASE in config:
        cg.add(var.set_phase_sensor(await cg.get_variable(config[CONF_PHASE])))
    if CONF_RUNNING in config:
        cg.add(var.set_running_sensor(await cg.get_variable(config[CONF_RUNNING])))
