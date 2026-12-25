#include "JsoncStripper.hpp"

#include <cctype>

namespace MarcSLM {
namespace Config {

std::string JsoncStripper::stripComments(std::string_view input) {
    std::string pass1;
    pass1.reserve(input.size());

    // Strip UTF-8 BOM if present
    std::size_t i = 0;
    if (input.size() >= 3 &&
        static_cast<unsigned char>(input[0]) == 0xEF &&
        static_cast<unsigned char>(input[1]) == 0xBB &&
        static_cast<unsigned char>(input[2]) == 0xBF) {
        i = 3;
    }

    bool inString = false;
    bool inLineComment = false;
    bool inBlockComment = false;

    while (i < input.size()) {
        const char ch = input[i];
        const char next = (i + 1 < input.size()) ? input[i + 1] : '\0';

        if (inLineComment) {
            if (ch == '\n' || ch == '\r') {
                inLineComment = false;
                pass1.push_back(ch);
            }
            ++i;
            continue;
        }

        if (inBlockComment) {
            if (ch == '*' && next == '/') {
                inBlockComment = false;
                i += 2;
            } else {
                // Preserve line breaks so JSON parser error lines match the source file
                if (ch == '\n' || ch == '\r') {
                    pass1.push_back(ch);
                } else {
                    pass1.push_back(' ');
                }
                ++i;
            }
            continue;
        }

        if (inString) {
            pass1.push_back(ch);
            if (ch == '\\' && i + 1 < input.size()) {
                pass1.push_back(input[i + 1]);
                i += 2;
                continue;
            }
            if (ch == '"') {
                inString = false;
            }
            ++i;
            continue;
        }

        // Outside string and comments
        if (ch == '"') {
            inString = true;
            pass1.push_back(ch);
            ++i;
            continue;
        }

        if (ch == '/' && next == '/') {
            inLineComment = true;
            i += 2;
            continue;
        }

        if (ch == '/' && next == '*') {
            inBlockComment = true;
            i += 2;
            continue;
        }

        pass1.push_back(ch);
        ++i;
    }

    // Pass 2: remove trailing commas before '}' or ']' (outside string literals)
    std::string out;
    out.reserve(pass1.size());
    inString = false;

    for (std::size_t j = 0; j < pass1.size(); ++j) {
        const char ch = pass1[j];
        if (inString) {
            out.push_back(ch);
            if (ch == '\\' && j + 1 < pass1.size()) {
                out.push_back(pass1[++j]);
                continue;
            }
            if (ch == '"') {
                inString = false;
            }
            continue;
        }

        if (ch == '"') {
            inString = true;
            out.push_back(ch);
            continue;
        }

        if (ch == ',') {
            std::size_t k = j + 1;
            while (k < pass1.size() && std::isspace(static_cast<unsigned char>(pass1[k]))) {
                ++k;
            }
            if (k < pass1.size() && (pass1[k] == '}' || pass1[k] == ']')) {
                // Skip trailing comma
                continue;
            }
        }

        out.push_back(ch);
    }

    return out;
}

} // namespace Config
} // namespace MarcSLM
