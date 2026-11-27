#!/usr/bin/env bash
# Smoke test: build mp-render, render samples/demo.md, and verify that
# every expected token appears in the output. Exits 0 on success.

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "${ROOT}"

if [[ ! -x build/mp-render ]]; then
    echo "==> building mp-render"
    cmake -B build >/dev/null
    cmake --build build --target mp-render -j >/dev/null
fi

OUT=$(mktemp /tmp/mp-render-test.XXXXXX.html)
FIXTURE=$(mktemp /tmp/mp-render-test.XXXXXX.md)
trap 'rm -f "$OUT" "$FIXTURE"' EXIT

./build/mp-render samples/demo.md > "$OUT" 2>/dev/null

pass=0
fail=0
expect() {
    local label="$1"; local pattern="$2"; local min="${3:-1}"
    local count
    count=$(grep -c -F -- "$pattern" "$OUT" || true)
    if [[ "$count" -ge "$min" ]]; then
        printf "  ok  %-35s (%d)\n" "$label" "$count"
        pass=$((pass+1))
    else
        printf "  FAIL %-35s want>=%d got %d\n" "$label" "$min" "$count"
        fail=$((fail+1))
    fi
}

forbid() {
    local label="$1"; local pattern="$2"
    if ! grep -q -F "$pattern" "$OUT"; then
        printf "  ok  %-35s (absent)\n" "$label"
        pass=$((pass+1))
    else
        printf "  FAIL %-35s should NOT appear\n" "$label"
        fail=$((fail+1))
    fi
}

echo "== rendering features =="
expect "markdown body wrapper"  'class="markdown-body"'
expect "h1 heading"             '<h1>mark-preview demo</h1>'
expect "GFM table"              '<table>'
expect "task-list checkbox"     '<input type="checkbox"'
expect "strikethrough"          '<del>strike</del>'
expect "autolink"               '<a href="https://github.com">'
expect "code block ruby"        'class="language-ruby"'
expect "code block go"          'class="language-go"'
expect "code block mermaid"     'class="language-mermaid"'
expect "math display dollar"    '<span class="mp-math">$$'
expect "math inline dollar"     '<span class="mp-math">$E = mc^2$</span>'

echo "== bundled asset URLs =="
expect "github-light.css link"  'github-light.css'
expect "highlight css link"     'highlight/github.min.css'
expect "MathJax SVG bundle"     'mathjax/tex-svg-full.js'
expect "Mermaid chart bundle"   'mermaid/mermaid-11.min.js'
expect "highlight js"           'highlight/highlight.min.js'
expect "app.js"                 'app.js'

echo "== base url =="
expect "base href points at md dir"  '<base href="file://'
expect "base ends with samples/"     'samples/">'

echo "== safety =="
forbid "raw <script>alert escaped" "<script>alert"

cat > "$FIXTURE" <<'EOF'
---
title: Metadata
---

Heading
---

Inline \(x_a^2 + x_b^2\), escaped \$5 and $10 or $20, and `\(literal\)` and `$x$`.

$$
\begin{aligned}
x_a & = x_b \\
y_a & = y_b
\end{aligned}
$$

\[\begin{pmatrix} a & b \\ c & d \end{pmatrix}\]

\begin{align}
c_a &= a + b \label{eq:sum}
\end{align}

---

> ---

***

```text
---
\[literal\]
```

---

```mermaid
xychart
  line [1, 4, 9]
```
EOF
./build/mp-render "$FIXTURE" > "$OUT" 2>/dev/null

echo "== page breaks and TeX preservation =="
if [[ $(grep -c -F '<hr data-mp-page-break>' "$OUT") == 2 ]]; then
    echo "  ok  only genuine separators are navigable"
    pass=$((pass+1))
else
    echo "  FAIL expected exactly two navigable separators"
    fail=$((fail+1))
fi
expect "Setext heading preserved"  '<h2>Heading</h2>'
expect "inline TeX preserved"      '<span class="mp-math">\(x_a^2 + x_b^2\)</span>'
expect "aligned math preserved"    'x_a &amp; = x_b \\'
expect "matrix math preserved"     '<span class="mp-math">\[\begin{pmatrix} a &amp; b \\ c &amp; d \end{pmatrix}\]</span>'
expect "bare AMS math preserved"   '<span class="mp-math">\begin{align}'
expect "currency left alone"       'escaped $5 and $10 or $20'
expect "inline code left alone"    '<code>\(literal\)</code> and <code>$x$</code>'
expect "fenced TeX left alone"      '\[literal\]'
expect "chart source preserved"    'line [1, 4, 9]'

printf '%s\r\n' '- [ ] Unchecked, with a literal [x]' \
    $'\t- [X] Nested task' '1. [x] Ordered task' '' \
    '```md' '- [ ] Example only' '```' > "$FIXTURE"
./build/mp-render "$FIXTURE" > "$OUT" 2>/dev/null

echo "== task checkbox markup =="
expect "interactive task IDs"   'data-mp-task=' 3
expect "checked states"         'disabled checked data-mp-task=' 2
expect "literal [x] unchanged"  'Unchecked, with a literal [x]'
expect "fenced example intact"  '- [ ] Example only'
expect "script policy"         "script-src 'nonce-"

echo
echo "Result: pass=$pass fail=$fail"
exit "$fail"
