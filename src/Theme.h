#pragma once

#include <map>
#include <optional>
#include <string>

namespace mp {

enum class Theme { Light, Dark };

struct OmarchyPalette {
    Theme mode;
    std::map<std::string, std::string> colors;

    bool operator==(const OmarchyPalette& other) const {
        return mode == other.mode && colors == other.colors;
    }
    bool operator!=(const OmarchyPalette& other) const { return !(*this == other); }

    std::string CssVariables() const;
};

class ThemeDetector {
public:
    // Read system color scheme via wxSystemSettings.
    static Theme Detect();
    static std::optional<OmarchyPalette> ReadOmarchyPalette();
};

inline const char* ThemeName(Theme t) { return t == Theme::Dark ? "dark" : "light"; }

} // namespace mp
