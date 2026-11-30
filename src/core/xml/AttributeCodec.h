#pragma once

#include <string>

namespace csdstudio::core {

class AttributeCodec {
public:
    // Encodes a UTF-8 string for double-quoted XML attributes matching Cocos Studio 3.10:
    // escapes &, <, >, ", \n -> &#xA;, \r -> &#xD; leaves single quotes unescaped.
    static std::string encode(const std::string& value);

    // Decodes standard XML entities (&amp;, &lt;, &gt;, &quot;, &apos;) and
    // numeric character references (&#10;, &#xA;, etc.) to UTF-8.
    static std::string decode(const std::string& raw);
};

} // namespace csdstudio::core
