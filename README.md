# omarchy-mdv

A Markdown viewer for Omarchy that follows your desktop theme, lets you
check off tasks in the source file, and renders math and diagrams offline.

Forked from [komagata/mark-preview](https://github.com/komagata/mark-preview).

## Install on Omarchy

```sh
omarchy pkg add wxwidgets-gtk3 webkit2gtk-4.1 cmark-gfm cmake pkgconf python curl
git clone https://github.com/LinusDeWinter/omarchy-mdv.git
cd omarchy-mdv
./scripts/fetch-assets.sh
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
install -Dm755 build/mark-preview "$HOME/.local/bin/omarchy-mdv"
```

You can also run `./build/mark-preview` from the checkout. The CMake build still
uses the upstream executable name; the local install above exposes `omarchy-mdv`.

## Features

- **GitHub Flavored Markdown** with interactive task lists and automatic reloads on file changes.
- **Live Omarchy colors** for Markdown, code, and diagrams, with built-in GitHub light and dark palettes available.
- **LaTeX math** via MathJax, **diagrams and XY charts** via Mermaid, and **syntax highlighting** via highlight.js. All three render offline.

## Usage

```sh
omarchy-mdv path/to/file.md
omarchy-mdv --default path/to/file.md
omarchy-mdv --help
omarchy-mdv --version
```

Click a task checkbox, or focus it with `Tab` and press `Space`, to toggle it.
The viewer saves the change immediately to the Markdown file, changing only
the marker (`- [ ]` ↔ `- [x]`). Read-only files display disabled checkboxes.
If the file changed since it was rendered, the viewer reloads it before you try again.

Open previews follow the active Omarchy palette when it changes. If no Omarchy
palette is available, the viewer follows the system's light/dark preference
using its built-in GitHub palettes. `--default` (or `-d`) uses the built-in
palette selected by the system's appearance at launch and keeps it for that window.

Launch under native Wayland (the default on Hyprland) — **do not set
`GDK_BACKEND=x11`**: on at least some HiDPI / multi-monitor setups the
XWayland route stops delivering mouse-wheel and scrollbar input to the
embedded WebKit view, while keyboard input still works.

Inside the window:

| Action          | Shortcut         |
| --------------- | ---------------- |
| Open file       | `Ctrl+O`         |
| Reload          | `Ctrl+R`         |
| Close file      | `Ctrl+W`         |
| Quit            | `Ctrl+Q`         |
| Zoom in / out   | `Ctrl++` / `Ctrl+-` |
| Reset zoom      | `Ctrl+0`         |
| Scroll down / up | `j` / `k`       |
| Previous / next page | `h` / `l`   |

A page starts at the top of the document or at a standalone `---` horizontal rule.
Use `$…$` or `\(...\)` for inline math, and `$$…$$` or `\[...\]` for display math.
Standalone AMS environments such as `\begin{align}…\end{align}` also work.
For an offline data chart, use a fenced `mermaid` block containing `xychart` and
a series such as `line [1, 4, 9]`.

Drag and drop a `.md` file onto the window to open it.

External `http(s)` links open in the OS default browser. Relative links to
other `.md` files reopen inside the viewer. Images and other relative
assets are loaded from the markdown file's directory.

## Tests

```sh
./scripts/test-render.sh
```

The script uses `build/mp-render`, a console-only renderer, to check rendered
HTML for GFM tables and tasks, math, bundled assets, and page separators.

## License

MIT. See [LICENSE](LICENSE) for upstream and bundled-asset notices.
