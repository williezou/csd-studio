#include "core/xml/AttributeCodec.h"

#include <cctype>
#include <cstdint>
#include <cstdlib>

namespace csdstudio::core {

namespace {

void appendUtf8(std::string& out, uint32_t cp) {
    if (cp <= 0x7Fu) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FFu) {
        out.push_back(static_cast<char>(0xC0u | (cp >> 6)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else if (cp <= 0xFFFFu) {
        out.push_back(static_cast<char>(0xE0u | (cp >> 12)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else if (cp <= 0x10FFFFu) {
        out.push_back(static_cast<char>(0xF0u | (cp >> 18)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    }
}

} // namespace

std::string AttributeCodec::encode(const std::string& value) {
    std::string out;
    out.reserve(value.size() + 8);
    for (char ch : value) {
        switch (ch) {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '"': out += "&quot;"; break;
            case '\n': out += "&#xA;"; break;
            case '\r': out += "&#xD;"; break;
            default: out.push_back(ch); break;
        }
    }
    return out;
}

std::string AttributeCodec::decode(const std::string& raw) {
    std::string out;
    out.reserve(raw.size());
    const size_t n = raw.size();
    size_t i = 0;
    while (i < n) {
        if (raw[i] != '&') {
            out.push_back(raw[i++]);
            continue;
        }
        size_t semi = raw.find(';', i + 1);
        if (semi == std::string::npos || semi == i + 1 || (semi - i) > 16) {
            out.push_back(raw[i++]);
            continue;
        }
        std::string body = raw.substr(i + 1, semi - i - 1);
        if (body[0] == '#' && body.size() >= 2) {
            bool hex = (body[1] == 'x' || body[1] == 'X');
            const char* digits = body.c_str() + (hex ? 2 : 1);
            if (*digits != '\0') {
                char* endPtr = nullptr;
                unsigned long cp = std::strtoul(digits, &endPtr, hex ? 16 : 10);
                if (endPtr && *endPtr == '\0' && cp <= 0x10FFFFul) {
                    appendUtf8(out, static_cast<uint32_t>(cp));
                    i = semi + 1;
                    continue;
                }
            }
        } else if (body == "amp") {
            out.push_back('&');
            i = semi + 1;
            continue;
        } else if (body == "lt") {
            out.push_back('<');
            i = semi + 1;
            continue;
        } else if (body == "gt") {
            out.push_back('>');
            i = semi + 1;
            continue;
        } else if (body == "quot") {
            out.push_back('"');
            i = semi + 1;
            continue;
        } else if (body == "apos") {
            out.push_back('\'');
            i = semi + 1;
            continue;
        }
        out.push_back(raw[i++]);
    }
    return out;
}

} // namespace csdstudio::core
