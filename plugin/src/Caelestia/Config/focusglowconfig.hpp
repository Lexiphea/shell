#pragma once

#include "settings/objectnode.hpp"
#include "common.hpp"

namespace caelestia::shell::config {

class FocusGlowConfig : public settings::ObjectNode {
    CONFIG_NODE(FocusGlowConfig, settings::ObjectNode)

    CONFIG_PROPERTY(bool, enabled, true)
};

} // namespace caelestia::shell::config
