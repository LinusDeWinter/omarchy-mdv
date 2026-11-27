#include "Theme.h"

#include <wx/filename.h>
#include <wx/settings.h>
#include <wx/utils.h>

#include <fstream>
#include <initializer_list>
#include <regex>

namespace mp {

std::string OmarchyPalette::CssVariables() const {
    std::string css;
    for (const auto& [role, color] : colors) css += "--mp-" + role + ":" + color + ";";
    return css;
}

std::optional<OmarchyPalette> ThemeDetector::ReadOmarchyPalette() {
#ifdef __linux__
    const wxString home = wxGetHomeDir();
    const wxString state = home + "/.local/state";
    wxString state_home;
    wxGetEnv("XDG_STATE_HOME", &state_home);
    wxString config_home;
    wxGetEnv("XDG_CONFIG_HOME", &config_home);
    const wxString config = config_home.empty() ? home + "/.config" : config_home;

    const wxString theme_paths[] = {
        state + "/omarchy/current/theme/",
        state_home.empty() || state_home == state ? wxString() : state_home + "/omarchy/current/theme/",
        config + "/omarchy/current/theme/"
    };
    // Only accept color literals and mode names, never insert raw TOML into HTML.
    static const std::regex entry(
        R"re(^\s*(["']?)([a-z0-9_]+)\1\s*=\s*(["']?)(#[0-9a-fA-F]{6}|light|dark)\3\s*(?:#.*)?$)re");
    for (const auto& dir : theme_paths) {
        if (dir.empty()) continue;
        std::ifstream file((dir + "colors.toml").fn_str().data());
        if (!file) continue;

        std::map<std::string, std::string> entries;
        std::string line;
        while (std::getline(file, line)) {
            std::smatch match;
            if (std::regex_match(line, match, entry)) {
                entries[match[2].str()] = match[4].str();
            }
        }

        const auto color = [&](std::initializer_list<const char*> keys) -> std::string {
            for (const char* key : keys) {
                const auto found = entries.find(key);
                if (found != entries.end() && found->second.front() == '#') return found->second;
            }
            return {};
        };
        const auto background = color({"background", "bg", "color0"});
        const auto foreground = color({"foreground", "fg", "color7"});
        if (background.empty() || foreground.empty()) continue;

        auto mode = entries["mode"];
        if (mode != "light" && mode != "dark") mode = entries["theme_type"];
        if (mode != "light" && mode != "dark") {
            const auto rgb = std::stoul(background.substr(1), nullptr, 16);
            const auto brightness = (rgb >> 16) + ((rgb >> 8) & 0xff) + (rgb & 0xff);
            mode = wxFileName::FileExists(dir + "light.mode") || brightness > 382 ? "light" : "dark";
        }
        OmarchyPalette palette{mode == "light" ? Theme::Light : Theme::Dark, {
            {"background", background}, {"foreground", foreground}
        }};
        const auto add = [&](const char* role, std::initializer_list<const char*> keys) {
            auto value = color(keys);
            if (!value.empty()) palette.colors.emplace(role, std::move(value));
        };
        add("accent", {"accent", "blue", "color4"});
        add("selection", {"selection"});
        add("red", {"red", "color1"});
        add("green", {"green", "color2"});
        add("yellow", {"yellow", "color3"});
        add("blue", {"blue", "color4"});
        add("magenta", {"magenta", "color5"});
        add("cyan", {"cyan", "color6"});
        return palette;
    }
#endif
    return std::nullopt;
}

Theme ThemeDetector::Detect() {
#if wxCHECK_VERSION(3, 1, 3)
    if (wxSystemSettings::GetAppearance().IsDark()) return Theme::Dark;
#else
    wxColour bg = wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOW);
    int luminance = (bg.Red() * 299 + bg.Green() * 587 + bg.Blue() * 114) / 1000;
    if (luminance < 128) return Theme::Dark;
#endif
    return Theme::Light;
}

} // namespace mp
