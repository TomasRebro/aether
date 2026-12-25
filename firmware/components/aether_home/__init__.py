import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import esp32, select
from esphome.const import CONF_ID

# Reads values from Home Assistant's REST API. The address, access token,
# entities and interval are set in the device's web UI, not in YAML.
AUTO_LOAD = ["json"]
DEPENDENCIES = ["network", "esp32", "select"]

CONF_LANGUAGE_SELECT = "language_select"

aether_ns = cg.esphome_ns.namespace("aether")
AetherHome = aether_ns.class_("AetherHome", cg.Component)

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(CONF_ID): cv.declare_id(AetherHome),
        # Names the values carried over from firmware 1.1.x in this language.
        cv.Required(CONF_LANGUAGE_SELECT): cv.use_id(select.Select),
    }
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    cg.add(var.set_language_select(await cg.get_variable(config[CONF_LANGUAGE_SELECT])))
    esp32.include_builtin_idf_component("esp_http_client")
    esp32.require_certificate_bundle()
