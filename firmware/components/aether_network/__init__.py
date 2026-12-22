import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.const import CONF_ID

# Chooses between DHCP and a static IP address at runtime. The address is set
# in the device's web UI, not in YAML; don't combine it with wifi: manual_ip.
DEPENDENCIES = ["wifi", "esp32"]

aether_ns = cg.esphome_ns.namespace("aether")
AetherNetwork = aether_ns.class_("AetherNetwork", cg.Component)

CONFIG_SCHEMA = cv.Schema(
    {cv.GenerateID(CONF_ID): cv.declare_id(AetherNetwork)}
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
