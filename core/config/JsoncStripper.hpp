#ifndef MARCSLM_CORE_CONFIG_JSONCSTRIPPER_HPP
#define MARCSLM_CORE_CONFIG_JSONCSTRIPPER_HPP

#include <string>
#include <string_view>

namespace MarcSLM {
namespace Config {

/**
 * @brief Pure C++17 JSON-with-Comments (JSONC) preprocessor.
 *
 * Safely strips `//` single-line comments, `/* ... * /` block comments, and
 * trailing commas before `}` or `]` while preserving string literals (`"..."`
 * with `\"` and `\\` escapes) and preserving original line numbers.
 */
class JsoncStripper {
public:
    static std::string stripComments(std::string_view jsoncInput);
};

} // namespace Config
} // namespace MarcSLM

#endif // MARCSLM_CORE_CONFIG_JSONCSTRIPPER_HPP
