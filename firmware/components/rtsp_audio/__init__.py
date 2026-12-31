import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import microphone
from esphome.const import CONF_ID, CONF_PORT
from esphome.types import ConfigType

DEPENDENCIES = ["network", "microphone"]
CODEOWNERS = ["@alexjurkiewicz"]

CONF_MICROPHONE = "microphone"
CONF_SESSION_NAME = "session_name"
CONF_PACKET_SAMPLES = "packet_samples"

Namespace = cg.esphome_ns.namespace("rtsp_audio")
RTSPAudio = Namespace.class_("RTSPAudio", cg.Component)

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(RTSPAudio),
        cv.Required(CONF_MICROPHONE): cv.use_id(microphone.Microphone),
        cv.Optional(CONF_PORT, default=8554): cv.port,
        cv.Optional(CONF_SESSION_NAME, default="ESP32 Audio"): cv.string,
        cv.Optional(CONF_PACKET_SAMPLES, default=240): cv.int_range(min=60, max=960),
    }
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config: ConfigType) -> None:
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    mic = await cg.get_variable(config[CONF_MICROPHONE])
    cg.add(var.set_microphone(mic))
    cg.add(var.set_port(config[CONF_PORT]))
    cg.add(var.set_session_name(config[CONF_SESSION_NAME]))
    cg.add(var.set_packet_samples(config[CONF_PACKET_SAMPLES]))
