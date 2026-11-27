(function () {
  var cfg = window.__MARK_PREVIEW__ || { theme: 'light', scrollY: 0 };

  var taskBridge = window.mpTask || window.webkit?.messageHandlers?.mpTask;
  if (cfg.editTasks && window.location.protocol === 'file:' && typeof taskBridge?.postMessage === 'function') {
    document.querySelectorAll('input.mp-task[data-mp-task^="' + cfg.taskToken + ':"]').forEach(function (box) {
      box.disabled = false;
      box.addEventListener('click', function (event) {
        if (!event.isTrusted) {
          event.preventDefault();
          return;
        }
        taskBridge.postMessage(box.dataset.mpTask + ':' + Number(box.checked));
      });
    });
  }

  var lastJump;
  var scrolledByUser = false;

  function jumpToPage(direction) {
    var y = window.scrollY;
    var offsets = [0];
    document.querySelectorAll('[data-mp-page-break]').forEach(function (separator) {
      offsets.push(Math.max(0, Math.round(y + separator.getBoundingClientRect().top - 20)));
    });
    // At the end of a short document, multiple page starts can clamp to
    // the same scroll position. Keep the last logical destination.
    var from = lastJump && Math.abs(lastJump.y - y) < 1 ? offsets[lastJump.index] : y;
    var index = -1;
    if (direction > 0) {
      index = offsets.findIndex(function (offset) { return offset > from + 1; });
    } else {
      for (var i = offsets.length - 1; i >= 0; --i) {
        if (offsets[i] < from - 1) {
          index = i;
          break;
        }
      }
    }
    if (index < 0) return;
    window.scrollTo(0, offsets[index]);
    lastJump = { index: index, y: window.scrollY };
  }

  window.addEventListener('keydown', function (e) {
    if (e.defaultPrevented || e.altKey || e.ctrlKey || e.metaKey || e.shiftKey || e.isComposing) return;
    if (e.target instanceof Element &&
        (e.target.isContentEditable || e.target.closest('input, textarea, select'))) return;
    switch (e.key) {
      case 'j':
      case 'k':
        lastJump = undefined;
        window.scrollBy(0, e.key === 'j' ? 60 : -60);
        break;
      case 'h':
      case 'l':
        jumpToPage(e.key === 'l' ? 1 : -1);
        break;
      default:
        return;
    }
    scrolledByUser = true;
    e.preventDefault();
  });

  var diagramSelector = '.language-mermaid, .lang-mermaid';
  if (window.hljs) {
    document.querySelectorAll('pre code').forEach(function (block) {
      if (block.matches(diagramSelector)) return;
      try { window.hljs.highlightElement(block); } catch (e) { /* ignore */ }
    });
  }

  async function renderDiagrams() {
    if (!window.mermaid) return;
    var options = {
      startOnLoad: false,
      theme: cfg.theme === 'dark' ? 'dark' : 'default',
      securityLevel: 'strict',
      suppressErrorRendering: true
    };
    if (document.documentElement.classList.contains('mp-omarchy')) {
      var style = getComputedStyle(document.documentElement);
      var color = function (role) { return style.getPropertyValue('--mp-' + role).trim(); };
      var background = color('background');
      var text = color('foreground');
      var accent = color('accent') || text;
      var series = [...new Set([accent, color('green'), color('yellow'), color('magenta'),
        color('cyan'), color('red'), color('blue'), text].filter(Boolean))];
      options.theme = 'base';
      options.themeVariables = {
        darkMode: cfg.theme === 'dark',
        background: background,
        primaryColor: background,
        primaryTextColor: text,
        primaryBorderColor: accent,
        lineColor: accent,
        textColor: text,
        xyChart: {
          backgroundColor: background,
          titleColor: text,
          xAxisLabelColor: text, xAxisTitleColor: text, xAxisTickColor: accent, xAxisLineColor: accent,
          yAxisLabelColor: text, yAxisTitleColor: text, yAxisTickColor: accent, yAxisLineColor: accent,
          plotColorPalette: series.join(',')
        }
      };
    }
    window.mermaid.initialize(options);
    var codes = Array.from(document.querySelectorAll('pre code')).filter(function (block) {
      return block.matches(diagramSelector);
    });
    for (var index = 0; index < codes.length; ++index) {
      var code = codes[index];
      try {
        var result = await window.mermaid.render('mp-diagram-' + index, code.textContent);
        var diagram = document.createElement('div');
        diagram.className = 'mermaid';
        diagram.innerHTML = result.svg;
        code.parentNode.replaceWith(diagram);
      } catch (e) { /* Keep the original source if the diagram is invalid. */ }
    }
  }

  async function renderMath() {
    if (!window.MathJax || !window.MathJax.startup.promise) return;
    var math = Array.from(document.querySelectorAll('.mp-math'));
    if (math.length === 0) return;
    var original = math.map(function (node) { return node.textContent; });
    try {
      await window.MathJax.startup.promise;
      await window.MathJax.typesetPromise(math);
      math.forEach(function (node, index) {
        if (node.querySelector('[data-mml-node="merror"]')) node.textContent = original[index];
      });
    } catch (e) {
      math.forEach(function (node, index) { node.textContent = original[index]; });
    }
  }

  function restoreScroll() {
    if (scrolledByUser || typeof cfg.scrollY !== 'number' || cfg.scrollY <= 0) return;
    window.scrollTo(0, cfg.scrollY);
  }
  window.requestAnimationFrame(restoreScroll);
  Promise.allSettled([renderMath(), renderDiagrams()]).then(function () {
    window.requestAnimationFrame(restoreScroll);
  });

  if (cfg.scrollY > 0) {
    window.addEventListener('pointerdown', function () {
      scrolledByUser = true;
    });
  }

  // Belt-and-braces wheel handler. WebKit2GTK under XWayland sometimes fails
  // to scroll the document on its own; explicitly call scrollBy here so the
  // viewer scrolls regardless of native behavior. preventDefault suppresses
  // the duplicate scroll if WebKit was going to handle it too.
  window.addEventListener('wheel', function (e) {
    if (e.ctrlKey) return; // let zoom pass through
    lastJump = undefined;
    scrolledByUser = true;
    var dy = e.deltaY;
    var dx = e.deltaX;
    if (e.deltaMode === 1) { dy *= 16; dx *= 16; } // LINE
    else if (e.deltaMode === 2) {                  // PAGE
      dy *= window.innerHeight;
      dx *= window.innerWidth;
    }
    window.scrollBy(dx, dy);
    e.preventDefault();
  }, { passive: false });

  // Hide the scrollbar thumb entirely when the window is not focused —
  // matches Nautilus / GNOME overlay scrollbar behavior.
  function setBlurredFlag(blurred) {
    document.documentElement.classList.toggle('mp-blurred', blurred);
  }
  window.addEventListener('blur',  function () { setBlurredFlag(true);  });
  window.addEventListener('focus', function () { setBlurredFlag(false); });
  setBlurredFlag(!document.hasFocus());
})();
