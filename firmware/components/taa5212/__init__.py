import esphome.codegen as cg
import esphome.config_validation as cv
from esphome import pins
from esphome.components import i2c
from esphome.const import CONF_ID
from esphome.types import ConfigType

DEPENDENCIES = ["i2c"]
CODEOWNERS = ["@alexjurkiewicz"]

CONF_BIAS_SWITCH_PIN = "bias_switch_pin"
CONF_INPUT_MODE = "input_mode"

Namespace = cg.esphome_ns.namespace("taa5212")
TAA5212 = Namespace.class_("TAA5212", cg.Component, i2c.I2CDevice)

INPUT_MODES = {
    "line": "line",
    "microphone": "microphone",
}

CONFIG_SCHEMA = (
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(TAA5212),
            cv.Required(CONF_BIAS_SWITCH_PIN): pins.internal_gpio_output_pin_schema,
            cv.Optional(CONF_INPUT_MODE, default="line"): cv.enum(INPUT_MODES, lower=True),
        }
    )
    .extend(cv.COMPONENT_SCHEMA)
    .extend(i2c.i2c_device_schema(0x50))
)


async def to_code(config: ConfigType) -> None:
    var = await i2c.new_i2c_component(config)
    await cg.add_pin(var.set_bias_switch_pin, config[CONF_BIAS_SWITCH_PIN])
    cg.add(var.set_default_microphone_mode(config[CONF_INPUT_MODE] == "microphone"))
