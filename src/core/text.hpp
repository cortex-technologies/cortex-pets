#pragma once
#include <string>

namespace pets {

std::string trim(const std::string& value);
std::string short_text(const std::string& text, std::size_t limit = 170);
std::string describe_tool(const std::string& tool, const std::string& file, const std::string& note);
std::string mood_of_tool(const std::string& tool);
std::string model_name(const std::string& id);

}
