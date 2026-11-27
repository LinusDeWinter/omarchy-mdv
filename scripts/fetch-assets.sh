#!/usr/bin/env bash
# Download third-party assets that get embedded into the binary at build time.
# Idempotent: skips files that already exist.

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
ASSETS="${ROOT_DIR}/assets"

MATHJAX_VERSION="3.2.2"
MERMAID_VERSION="11.17.0"
HLJS_VERSION="11.10.0"
GH_MD_CSS_VERSION="5.6.1"

mkdir -p \
    "${ASSETS}" \
    "${ASSETS}/mathjax" \
    "${ASSETS}/mermaid" \
    "${ASSETS}/highlight"

dl() {
    local url="$1"
    local dest="$2"
    if [[ -s "${dest}" ]]; then
        echo "  exists: ${dest#${ROOT_DIR}/}"
        return
    fi
    echo "  fetch:  ${dest#${ROOT_DIR}/}"
    curl --fail --silent --show-error --location --retry 2 --output "${dest}.tmp" "${url}"
    mv "${dest}.tmp" "${dest}"
}

echo "==> MathJax ${MATHJAX_VERSION}"
# SVG output includes glyph paths in the bundle and needs no runtime font downloads.
dl "https://cdn.jsdelivr.net/npm/mathjax@${MATHJAX_VERSION}/es5/tex-svg-full.js" \
   "${ASSETS}/mathjax/tex-svg-full.js"

echo "==> Mermaid ${MERMAID_VERSION}"
dl "https://cdn.jsdelivr.net/npm/mermaid@${MERMAID_VERSION}/dist/mermaid.min.js" \
   "${ASSETS}/mermaid/mermaid-11.min.js"

echo "==> highlight.js ${HLJS_VERSION}"
HLJS_BASE="https://cdn.jsdelivr.net/gh/highlightjs/cdn-release@${HLJS_VERSION}/build"
dl "${HLJS_BASE}/highlight.min.js"             "${ASSETS}/highlight/highlight.min.js"
dl "${HLJS_BASE}/styles/github.min.css"        "${ASSETS}/highlight/github.min.css"
dl "${HLJS_BASE}/styles/github-dark.min.css"   "${ASSETS}/highlight/github-dark.min.css"

echo "==> github-markdown-css ${GH_MD_CSS_VERSION}"
GH_MD_BASE="https://cdn.jsdelivr.net/npm/github-markdown-css@${GH_MD_CSS_VERSION}"
dl "${GH_MD_BASE}/github-markdown-light.css"   "${ASSETS}/github-light.css"
dl "${GH_MD_BASE}/github-markdown-dark.css"    "${ASSETS}/github-dark.css"

echo
echo "All assets present under: ${ASSETS}/"
