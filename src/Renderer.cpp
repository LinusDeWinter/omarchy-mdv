#include "Renderer.h"
#include "Resources.h"

#include <cmark-gfm.h>
#include <cmark-gfm-core-extensions.h>
#include <cmark-gfm-extension_api.h>

#include <wx/filename.h>
#include <wx/filesys.h>

#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <random>
#include <string>
#include <string_view>
#include <vector>

namespace mp {

namespace {

bool g_extensions_registered = false;

void EnsureExtensions() {
    if (g_extensions_registered) return;
    cmark_gfm_core_extensions_ensure_registered();
    g_extensions_registered = true;
}

void AttachExtension(cmark_parser* parser, const char* name) {
    cmark_syntax_extension* ext = cmark_find_syntax_extension(name);
    if (ext) cmark_parser_attach_syntax_extension(parser, ext);
}

// cmark handles backslashes before it consults inline extensions. Mark
// TeX opening delimiters without changing source positions.
// Markers left in code, URLs, or other literal content are restored below.
constexpr char kMathEscape = '\x1f';

std::string MarkMathDelimiters(std::string source) {
    for (size_t i = 0; i + 1 < source.size(); ++i) {
        if (source[i] != '\\') continue;
        if (source[i + 1] == '(' || source[i + 1] == '[' || source.compare(i, 7, "\\begin{") == 0)
            source[i] = kMathEscape;
        ++i;
    }
    return source;
}

void RestoreMathDelimiters(std::string& text) {
    for (char& ch : text) {
        if (ch == kMathEscape) ch = '\\';
    }
}

std::string EscapeHtml(std::string_view in) {
    std::string out;
    out.reserve(in.size());
    for (char c : in) {
        switch (c) {
            case '&':  out += "&amp;"; break;
            case '<':  out += "&lt;";  break;
            case '>':  out += "&gt;";  break;
            case '"':  out += "&quot;"; break;
            case '\'': out += "&#39;"; break;
            default:   out += c; break;
        }
    }
    return out;
}

int InlineChar(cmark_inline_parser* parser) {
    return cmark_inline_parser_is_eof(parser) ? 0 : cmark_inline_parser_peek_char(parser);
}

bool Consume(cmark_inline_parser* parser, std::string_view token) {
    const int start = cmark_inline_parser_get_offset(parser);
    for (const char ch : token) {
        if (InlineChar(parser) != ch) {
            cmark_inline_parser_set_offset(parser, start);
            return false;
        }
        cmark_inline_parser_advance_offset(parser);
    }
    return true;
}

bool ReadMath(cmark_inline_parser* parser, std::string_view closer, bool display, std::string& tex) {
    const bool dollar = closer.front() == '$';
    while (const int ch = InlineChar(parser)) {
        if (!display && (ch == '\n' || ch == '`')) return false;
        if (ch == closer.front() && Consume(parser, closer)) {
            if (tex.empty()) return false;
            if (!dollar) return true;
            const int next = InlineChar(parser);
            return next != '$' && (display ||
                (!std::isdigit(next) && !std::isspace(static_cast<unsigned char>(tex.back()))));
        }
        if (dollar && ch == '$') return false;
        tex += static_cast<char>(ch);
        cmark_inline_parser_advance_offset(parser);
        // An escaped delimiter is part of TeX, not the end of the expression.
        if (ch == '\\' && InlineChar(parser)) {
            tex += static_cast<char>(InlineChar(parser));
            cmark_inline_parser_advance_offset(parser);
        }
    }
    return false;
}

cmark_node* MatchMath(cmark_syntax_extension*, cmark_parser*, cmark_node*,
                     unsigned char ch, cmark_inline_parser* parser) {
    if (ch != '$' && ch != kMathEscape) return nullptr;
    const int start = cmark_inline_parser_get_offset(parser);
    cmark_inline_parser_advance_offset(parser);
    const int second = InlineChar(parser);
    std::string opener;
    std::string closer;
    bool display = false;
    if (ch == '$') {
        display = Consume(parser, "$");
        opener = closer = display ? "$$" : "$";
        // Treat longer runs of dollars as ordinary text.
        if ((start > 0 && cmark_inline_parser_peek_at(parser, start - 1) == '$') ||
            InlineChar(parser) == '$' || (!display && std::isspace(InlineChar(parser)))) {
            cmark_inline_parser_set_offset(parser, start);
            return nullptr;
        }
    } else if (second == '(' || second == '[') {
        display = second == '[';
        cmark_inline_parser_advance_offset(parser);
        opener = display ? "\\[" : "\\(";
        closer = display ? "\\]" : "\\)";
    } else if (Consume(parser, "begin{")) {
        // MathJax also accepts standalone AMS display environments.
        for (const std::string_view env : {"equation", "align", "alignat", "gather", "multline", "flalign"}) {
            for (const std::string_view suffix : {"}", "*}"}) {
                const std::string name = std::string(env) + std::string(suffix);
                if (!Consume(parser, name)) continue;
                opener = "\\begin{" + name;
                closer = "\\end{" + name;
                display = true;
                break;
            }
            if (display) break;
        }
    }

    std::string tex;
    if (!closer.empty() && ReadMath(parser, closer, display, tex)) {
        RestoreMathDelimiters(tex);
        cmark_node* node = cmark_node_new(CMARK_NODE_CUSTOM_INLINE);
        std::string html = "<span class=\"mp-math\">" + EscapeHtml(opener + tex + closer) + "</span>";
        cmark_node_set_on_enter(node, html.c_str());
        return node;
    }

    if (ch == '$') {
        cmark_inline_parser_set_offset(parser, start);
        return nullptr;
    }
    // An unmatched \[ or \( is an ordinary Markdown escape.
    const bool escaped_punctuation = second == '(' || second == '[';
    cmark_inline_parser_set_offset(parser, start + (escaped_punctuation ? 2 : 1));
    cmark_node* text = cmark_node_new(CMARK_NODE_TEXT);
    const char literal[] = {escaped_punctuation ? static_cast<char>(second) : '\\', '\0'};
    cmark_node_set_literal(text, literal);
    return text;
}

cmark_syntax_extension* NewMathExtension() {
    auto* extension = cmark_syntax_extension_new("mark-preview-math");
    auto* memory = cmark_get_default_mem_allocator();
    auto* special = cmark_llist_append(memory, nullptr, reinterpret_cast<void*>(static_cast<intptr_t>('$')));
    special = cmark_llist_append(memory, special, reinterpret_cast<void*>(static_cast<intptr_t>(kMathEscape)));
    cmark_syntax_extension_set_special_inline_chars(extension, special);
    cmark_syntax_extension_set_match_inline_func(extension, MatchMath);
    return extension;
}

std::string_view TrimLine(std::string_view line) {
    auto start = line.find_first_not_of(" \t\r");
    if (start == std::string_view::npos) return {};
    return line.substr(start, line.find_last_not_of(" \t\r") - start + 1);
}

void MarkPageBreaks(cmark_node* document, std::string_view source) {
    std::vector<std::string_view> lines;
    size_t start = 0;
    while (start < source.size()) {
        const size_t end = source.find_first_of("\r\n", start);
        lines.push_back(TrimLine(source.substr(start, end - start)));
        if (end == std::string_view::npos) break;
        start = end + ((source[end] == '\r' && source.substr(end, 2) == "\r\n") ? 2 : 1);
    }
    // Front matter is metadata when it starts with a YAML key and is closed.
    size_t front_matter_end = 0;
    if (!lines.empty() && lines.front() == "---") {
        size_t first = 1;
        while (first < lines.size() && (lines[first].empty() || lines[first].front() == '#')) ++first;
        if (first < lines.size() && lines[first].find(':') != std::string_view::npos) {
            for (size_t i = first + 1; i < lines.size(); ++i) {
                if (lines[i] == "---" || lines[i] == "...") {
                    front_matter_end = i + 1;
                    break;
                }
            }
        }
    }
    for (cmark_node* node = cmark_node_first_child(document); node;) {
        cmark_node* next = cmark_node_next(node);
        const auto line = static_cast<size_t>(cmark_node_get_start_line(node));
        if (cmark_node_get_type(node) == CMARK_NODE_THEMATIC_BREAK &&
            line > front_matter_end && line <= lines.size() && lines[line - 1] == "---") {
            cmark_node* separator = cmark_node_new(CMARK_NODE_CUSTOM_BLOCK);
            cmark_node_set_on_enter(separator, "<hr data-mp-page-break>");
            cmark_node_replace(node, separator);
            cmark_node_free(node);
        }
        node = next;
    }
}

bool NeedsRewrite(const char* url) {
    if (!url || !*url) return false;
    if (url[0] == '#') return false;       // in-page anchor
    if (url[0] == '/') return false;       // absolute path — let WebKit handle
    // URL with a scheme (http:, https:, file:, data:, mailto:, etc.)
    const char* p = url;
    while (*p && (isalnum((unsigned char)*p) || *p == '+' || *p == '-' || *p == '.')) ++p;
    if (*p == ':') return false;
    return true;
}

std::string RestoreLinkText(const char* text) {
    std::string restored;
    for (; *text; ++text) {
        if (*text != kMathEscape) restored += *text;
        else if (text[1] != '(' && text[1] != '[') restored += '\\';
    }
    return restored;
}

// Rewrite relative image/link URLs in the AST to absolute file:// URLs
// (resolved against base_prefix). WebKit's file:// same-origin policy treats
// the page file (loaded from /tmp/.../_page.html) and the markdown's local
// assets as distinct origins; absolutizing here side-steps the issue.
void RewriteUrls(cmark_node* root, const std::string& base_prefix) {
    cmark_iter* iter = cmark_iter_new(root);
    cmark_event_type ev;
    while ((ev = cmark_iter_next(iter)) != CMARK_EVENT_DONE) {
        if (ev != CMARK_EVENT_ENTER) continue;
        cmark_node* node = cmark_iter_get_node(iter);
        cmark_node_type t = cmark_node_get_type(node);
        if (t != CMARK_NODE_LINK && t != CMARK_NODE_IMAGE) continue;
        // Markdown URL escapes ordinarily remove the backslash.
        if (const char* url = cmark_node_get_url(node)) {
            std::string target = RestoreLinkText(url);
            if (!base_prefix.empty() && NeedsRewrite(target.c_str())) target.insert(0, base_prefix);
            cmark_node_set_url(node, target.c_str());
        }
        if (const char* title = cmark_node_get_title(node); title && std::string_view(title).find(kMathEscape) != std::string_view::npos)
            cmark_node_set_title(node, RestoreLinkText(title).c_str());
    }
    cmark_iter_free(iter);
}

std::string PageNonce() {
    std::random_device random;
    std::uniform_int_distribution<int> digit(0, 15);
    std::string nonce;
    for (int i = 0; i < 32; ++i) nonce += "0123456789abcdef"[digit(random)];
    return nonce;
}

void AddTaskCheckboxes(cmark_node* document, std::string_view source, RenderResult& result) {
    std::vector<size_t> line_starts{0};
    for (size_t end = source.find_first_of("\r\n"); end != std::string_view::npos;
         end = source.find_first_of("\r\n", line_starts.back())) {
        line_starts.push_back(end + (source.substr(end, 2) == "\r\n" ? 2 : 1));
    }

    auto* tasklist = cmark_find_syntax_extension("tasklist");
    auto* iter = cmark_iter_new(document);
    for (auto event = cmark_iter_next(iter); event != CMARK_EVENT_DONE; event = cmark_iter_next(iter)) {
        if (event != CMARK_EVENT_ENTER) continue;
        auto* item = cmark_iter_get_node(iter);
        if (cmark_node_get_type(item) != CMARK_NODE_ITEM ||
            cmark_node_get_syntax_extension(item) != tasklist) continue;

        const int line = cmark_node_get_start_line(item);
        const int column = cmark_node_get_start_column(item);
        if (line <= 0 || static_cast<size_t>(line) > line_starts.size() || column <= 0) continue;
        const size_t start = line_starts[line - 1] + column - 1;
        if (start >= source.size()) continue;
        const auto text = source.substr(start, source.find_first_of("\r\n", start) - start);
        const auto space = text.find_first_of(" \t");
        if (space == std::string_view::npos) continue;
        const auto marker = text.find_first_not_of(" \t", space);
        if (marker == std::string_view::npos) continue;
        const auto box = text.substr(marker, 3);
        if (box != "[ ]" && box != "[x]" && box != "[X]") continue;

        // Render the ordinary list item ourselves, with an ID tied to the source
        // byte and this page. cmark's task renderer always disables its inputs.
        auto* input = cmark_node_new(CMARK_NODE_CUSTOM_BLOCK);
        std::string html = "<input type=\"checkbox\" class=\"mp-task\" aria-label=\"Task status\" disabled";
        if (box != "[ ]") html += " checked";
        html += " data-mp-task=\"" + result.task_token + ":" + std::to_string(result.task_offsets.size()) + "\"> ";
        cmark_node_set_on_enter(input, html.c_str());
        if (cmark_node_prepend_child(item, input)) {
            cmark_node_set_syntax_extension(item, nullptr);
            result.task_offsets.push_back(start + marker + 1);
        } else {
            cmark_node_free(input);
        }
    }
    cmark_iter_free(iter);
}

std::string MarkdownToHtml(const std::string& md, RenderResult& result) {
    EnsureExtensions();

    // No CMARK_OPT_GITHUB_PRE_LANG: highlight.js and Mermaid expect
    // `<pre><code class="language-X">`, not `<pre lang="X">`.
    //
    // CMARK_OPT_UNSAFE: required so cmark-gfm doesn't strip file:// URLs as
    // "unsafe". The `tagfilter` extension still strips <script>, <iframe>,
    // <style>, etc. for the small XSS surface area we care about (viewing
    // local Markdown files written by the user).
    const int options = CMARK_OPT_DEFAULT
                      | CMARK_OPT_UNSAFE
                      | CMARK_OPT_FOOTNOTES
                      | CMARK_OPT_TABLE_PREFER_STYLE_ATTRIBUTES;

    cmark_parser* parser = cmark_parser_new(options);
    AttachExtension(parser, "table");
    AttachExtension(parser, "strikethrough");
    AttachExtension(parser, "autolink");
    AttachExtension(parser, "tagfilter");
    AttachExtension(parser, "tasklist");

    auto* math = NewMathExtension();
    cmark_parser_attach_syntax_extension(parser, math);
    const auto source = MarkMathDelimiters(md);
    cmark_parser_feed(parser, source.data(), source.size());
    cmark_node* doc = cmark_parser_finish(parser);

    MarkPageBreaks(doc, md);
    RewriteUrls(doc, result.base_url.utf8_string());
    AddTaskCheckboxes(doc, md, result);

    cmark_llist* extensions = cmark_parser_get_syntax_extensions(parser);
    char* html_c = cmark_render_html(doc, options, extensions);
    std::string html = html_c ? html_c : "";
    free(html_c);

    cmark_node_free(doc);
    cmark_parser_free(parser);
    cmark_syntax_extension_free(cmark_get_default_mem_allocator(), math);
    RestoreMathDelimiters(html);

    return html;
}

std::string EscapeHtml(const wxString& in) {
    return EscapeHtml(std::string_view(in.utf8_string()));
}

void ReplaceAll(std::string& s, const std::string& from, const std::string& to) {
    if (from.empty()) return;
    size_t pos = 0;
    while ((pos = s.find(from, pos)) != std::string::npos) {
        s.replace(pos, from.size(), to);
        pos += to.size();
    }
}

} // namespace

RenderResult Renderer::Render(const std::string& markdown_utf8,
                              const wxString&    file_path,
                              Theme              theme,
                              long               scroll_y,
                              const std::optional<OmarchyPalette>& palette,
                              bool edit_tasks) {
    RenderResult result;
    result.task_token = PageNonce();
    if (!file_path.empty()) {
        wxFileName fn(file_path);
        wxString dir = fn.GetPath();
        if (!dir.empty()) {
            wxFileName d;
            d.AssignDir(dir);
            result.base_url = wxFileSystem::FileNameToURL(d);
            if (!result.base_url.EndsWith("/")) result.base_url += "/";
        }
    }

    std::string body = MarkdownToHtml(markdown_utf8, result);

    std::string tmpl = Resources::GetTemplate();

    wxString title = file_path.empty() ? "mark-preview" : wxFileName(file_path).GetFullName();
    const char* theme_name = ThemeName(theme);
    const char* ghmd_css = (theme == Theme::Dark) ? "github-dark.css" : "github-light.css";
    const char* hljs_css = (theme == Theme::Dark) ? "github-dark.min.css" : "github.min.css";

    ReplaceAll(tmpl, "__THEME__", theme_name);
    ReplaceAll(tmpl, "__NONCE__", result.task_token);
    ReplaceAll(tmpl, "__EDIT_TASKS__", edit_tasks ? "true" : "false");
    ReplaceAll(tmpl, "__PALETTE_CLASS__", palette ? "mp-omarchy" : "");
    ReplaceAll(tmpl, "__PALETTE_VARS__", palette ? palette->CssVariables() : "");
    ReplaceAll(tmpl, "__TITLE__", EscapeHtml(title));
    ReplaceAll(tmpl, "__BASE_URL__", EscapeHtml(result.base_url));
    ReplaceAll(tmpl, "__ASSETS_URL__", EscapeHtml(Resources::GetAssetsBaseUrl()));
    ReplaceAll(tmpl, "__GHMD_CSS__", ghmd_css);
    ReplaceAll(tmpl, "__HLJS_CSS__", hljs_css);
    ReplaceAll(tmpl, "__SCROLL_Y__", std::to_string(scroll_y));
    ReplaceAll(tmpl, "__CONTENT__", body);

    result.html = std::move(tmpl);
    return result;
}

} // namespace mp
