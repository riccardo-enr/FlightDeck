// Reads a project's flightdeck.toml.
#pragma once

#include <string>

namespace fd {

// The TOML text as JSON, so both config formats share one reader. "" and an error if it is not valid.
std::string tomlToJson(const std::string& toml, std::string& error);

}  // namespace fd
