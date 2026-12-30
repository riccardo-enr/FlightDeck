#include "project.hpp"

#include <sstream>
#include <toml++/toml.hpp>

namespace fd {

std::string tomlToJson(const std::string& toml, std::string& error) {
  try {
    std::ostringstream json;
    json << toml::json_formatter{toml::parse(toml)};
    return json.str();
  } catch (const toml::parse_error& e) {
    error = "line " + std::to_string(e.source().begin.line) + ": " + std::string(e.description());
    return "";
  }
}

}  // namespace fd
