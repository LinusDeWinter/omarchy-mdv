#pragma once

#include "Theme.h"

#include <wx/string.h>
#include <string>
#include <vector>

namespace mp {

struct RenderResult {
    std::string html;
    wxString    base_url; // file:// URL to pass to wxWebView::SetPage as base
    std::string task_token;
    std::vector<size_t> task_offsets;
};

class Renderer {
public:
    // Convert markdown (UTF-8) to a complete HTML document using the embedded
    // template + GitHub CSS + MathJax/Mermaid/highlight.js asset URLs.
    //
    // `file_path` is the absolute path to the markdown file (used to build
    //   base_url so relative images/links resolve against its directory).
    // `scroll_y` is restored after render (use 0 for fresh load).
    static RenderResult Render(const std::string& markdown_utf8,
                               const wxString&    file_path,
                               Theme              theme,
                               long               scroll_y,
                               const std::optional<OmarchyPalette>& palette = std::nullopt,
                               bool               edit_tasks = false);
};

} // namespace mp
