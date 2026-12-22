import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import esp32
from esphome.const import CONF_ID

# Reads values from Home Assistant's REST API. The address, access token,
# entities and interval are set in the device's web UI, not in YAML.
AUTO_LOAD = ["json"]
DEPENDENCIES = ["network", "esp32"]

aether_ns = cg.esphome_ns.namespace("aether")
AetherHome = aether_ns.class_("AetherHome", cg.Component)

CONFIG_SCHEMA = cv.Schema(
    {cv.GenerateID(CONF_ID): cv.declare_id(AetherHome)}
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    esp32.include_builtin_idf_component("esp_http_client")
    esp32.require_certificate_bundle()
