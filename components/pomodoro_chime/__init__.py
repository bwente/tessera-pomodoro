"""Pomodoro's chime (the part "Chime", parts/chime.yaml): a soft chime on the screen's speaker when a phase ends.

It is apart from the timer so that the timer builds on every screen, with a speaker or without. It hands the timer a
way to ring (Pomodoro::set_chime) and plays sounds/chime.wav through the core's sound player (plugin_sound.h): a WAV
file of 16-bit samples, swap it to change the chime.
"""
from pathlib import Path

import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import smart_display, speaker, switch
from esphome.const import CONF_ID

from ..pomodoro import Pomodoro

DEPENDENCIES = ["smart_display", "speaker", "pomodoro"]

CONF_POMODORO = "pomodoro"
CONF_SPEAKER = "speaker"
CONF_CHIME_ON = "chime_on"
CHIME = Path(__file__).parent / "sounds" / "chime.wav"

chime_ns = cg.esphome_ns.namespace("pomodoro_chime")
PomodoroChime = chime_ns.class_("PomodoroChime", cg.Component)


def check_chime(config):
    smart_display.read_sound(CHIME)
    return config


CONFIG_SCHEMA = cv.All(
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(PomodoroChime),
            cv.Required(CONF_POMODORO): cv.use_id(Pomodoro),
            cv.Required(CONF_SPEAKER): cv.use_id(speaker.Speaker),
            cv.Required(CONF_CHIME_ON): cv.use_id(switch.Switch),
        }
    ).extend(cv.COMPONENT_SCHEMA),
    check_chime,
)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    cg.add(var.set_pomodoro(await cg.get_variable(config[CONF_POMODORO])))
    cg.add(var.set_speaker(await cg.get_variable(config[CONF_SPEAKER])))
    cg.add(var.set_chime_on(await cg.get_variable(config[CONF_CHIME_ON])))
    cg.add(var.set_chime(smart_display.sound(config[CONF_ID], "chime", CHIME)))
