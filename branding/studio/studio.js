/* PatternSeeker icon studio — interaction and local export. Everything runs in this page. */
(function () {
  'use strict';

  const M = window.PatternSeekerMarks;
  const $ = function (id) { return document.getElementById(id); };
  const state = Object.assign({}, M.DEFAULTS);
  const directionOrder = ['trace', 'orbit', 'weave'];
  const tileOrder = Object.keys(M.TILES);
  const captions = {
    trace: 'A single luminous stroke',
    orbit: 'One route, wound inward',
    weave: 'Three clear routes. Earlier attempts gather behind.'
  };

  function echoLimit(direction) {
    return direction === 'weave' ? 6 : 3;
  }

  function uidFor(direction, view) {
    return 'ps-' + state.direction + '-' + direction + (view ? '-' + view : '');
  }

  function svgFor(direction, config, view) {
    return M.buildIcon(Object.assign({}, config || state, { direction: direction }), uidFor(direction, view));
  }

  function paintHero() {
    $('hero-art').innerHTML = svgFor(state.direction, null, 'hero');
    $('mark-name').textContent = M.DIRECTIONS[state.direction].name;
    $('mark-tagline').textContent = M.DIRECTIONS[state.direction].tagline;
    $('direction-description').textContent = M.DIRECTIONS[state.direction].description;
    $('mark-caption').textContent = captions[state.direction];
    $('specimen-count').textContent = '0' + (directionOrder.indexOf(state.direction) + 1) + ' / 03';
  }

  function paintSpecimens() {
    $('sample-avatar').innerHTML = svgFor(state.direction, Object.assign({}, state, { corner: 256 }), 'avatar');
    $('sample-app').innerHTML = svgFor(state.direction, null, 'bar');
    // A soft shadow is an intentional contrast test against a light surface.
    $('sample-white').innerHTML = svgFor(state.direction, null, 'light');
    document.querySelectorAll('.direction-thumb').forEach(function (host) {
      host.innerHTML = svgFor(host.dataset.thumb, null, 'thumb');
    });
  }

  function paintControls() {
    $('echoes').max = echoLimit(state.direction);
    // Trace and Orbit echo the whole mark as rings. Each of Weave's earlier
    // passes adds a faint set of three routes behind the three clear ones.
    const echoLabel = state.direction === 'weave' ? 'Earlier passes' : 'Echoes';
    $('echoes-label').textContent = echoLabel;
    $('echoes').setAttribute('aria-label', 'Number of ' + echoLabel.toLowerCase());
    ['stroke', 'head', 'echoes', 'corner'].forEach(function (key) {
      const input = $(key);
      input.value = state[key];
      setTrackFill(input);
      $(key + '-out').textContent = state[key];
    });
    $('accent-hex').textContent = state.accent;
    document.querySelectorAll('.swatch').forEach(function (button) {
      const selected = button.dataset.color.toUpperCase() === state.accent.toUpperCase();
      button.setAttribute('aria-checked', String(selected));
      button.tabIndex = selected ? 0 : -1;
    });
    document.querySelectorAll('.tile-option').forEach(function (button) {
      const selected = button.dataset.tile === state.tile;
      button.setAttribute('aria-checked', String(selected));
      button.tabIndex = selected ? 0 : -1;
    });
    $('tile-out').textContent = M.TILES[state.tile].name;
    document.querySelectorAll('.shape-option').forEach(function (button) {
      const selected = button.dataset.shape === state.headShape;
      button.setAttribute('aria-checked', String(selected));
      button.tabIndex = selected ? 0 : -1;
    });
    document.querySelectorAll('.direction-card').forEach(function (button) {
      const selected = button.dataset.direction === state.direction;
      button.setAttribute('aria-checked', String(selected));
      button.tabIndex = selected ? 0 : -1;
    });
  }

  function setTrackFill(input) {
    const min = Number(input.min);
    const max = Number(input.max);
    const pct = ((Number(input.value) - min) / (max - min)) * 100;
    input.style.setProperty('--fill', pct + '%');
  }

  function render() {
    paintHero();
    paintSpecimens();
    paintControls();
  }

  let statusTimer;
  function say(message, error) {
    const el = $('status');
    el.textContent = message;
    el.style.color = error ? '#ff9d9d' : '#7ff1d4';
    window.clearTimeout(statusTimer);
    statusTimer = window.setTimeout(function () { el.textContent = ''; }, 4500);
  }

  async function copyText(text) {
    // navigator.clipboard is unavailable on some file:// setups; a hidden textarea is the fallback.
    if (navigator.clipboard && window.isSecureContext) {
      try { await navigator.clipboard.writeText(text); return true; } catch (e) { /* fall through */ }
    }
    const area = document.createElement('textarea');
    area.value = text;
    area.setAttribute('readonly', '');
    area.style.position = 'fixed';
    area.style.opacity = '0';
    document.body.appendChild(area);
    area.select();
    let ok = false;
    try { ok = document.execCommand('copy'); } catch (e) { ok = false; }
    document.body.removeChild(area);
    return ok;
  }

  function download(filename, text) {
    const blob = new Blob([text], { type: 'image/svg+xml;charset=utf-8' });
    const url = URL.createObjectURL(blob);
    const a = document.createElement('a');
    a.href = url;
    a.download = filename;
    document.body.appendChild(a);
    a.click();
    document.body.removeChild(a);
    window.setTimeout(function () { URL.revokeObjectURL(url); }, 1500);
  }

  /* ---------- Build controls ---------- */

  // Shared arrow-key behavior for the three radio groups (directions, colors, tiles).
  function arrowIndex(event, current, count) {
    if (event.key === 'ArrowRight' || event.key === 'ArrowDown') return (current + 1) % count;
    if (event.key === 'ArrowLeft' || event.key === 'ArrowUp') return (current - 1 + count) % count;
    if (event.key === 'Home') return 0;
    if (event.key === 'End') return count - 1;
    return -1;
  }

  function initSwatches() {
    const host = $('accent-swatches');
    M.ACCENTS.forEach(function (accent) {
      const button = document.createElement('button');
      button.type = 'button';
      button.className = 'swatch';
      button.dataset.color = accent.value;
      button.title = accent.name;
      button.setAttribute('aria-label', accent.name);
      button.setAttribute('role', 'radio');
      button.style.background = accent.value;
      button.addEventListener('click', function () {
        state.accent = accent.value;
        render();
      });
      button.addEventListener('keydown', function (event) {
        const index = M.ACCENTS.indexOf(accent);
        const nextIndex = arrowIndex(event, index, M.ACCENTS.length);
        if (nextIndex < 0) return;
        event.preventDefault();
        const next = M.ACCENTS[nextIndex];
        state.accent = next.value;
        render();
        const target = host.querySelector('[data-color="' + next.value + '"]');
        if (target) target.focus();
      });
      host.appendChild(button);
    });
  }

  function initTiles() {
    const host = $('tile-options');
    tileOrder.forEach(function (key, index) {
      const tile = M.TILES[key];
      const button = document.createElement('button');
      button.type = 'button';
      button.className = 'tile-option';
      button.dataset.tile = key;
      button.setAttribute('role', 'radio');
      const chip = document.createElement('span');
      chip.className = 'tile-chip';
      chip.style.background = 'linear-gradient(135deg, ' + tile.top + ', ' + tile.bottom + ')';
      const label = document.createElement('span');
      label.textContent = tile.name;
      button.appendChild(chip);
      button.appendChild(label);
      button.addEventListener('click', function () {
        state.tile = key;
        render();
      });
      button.addEventListener('keydown', function (event) {
        const nextIndex = arrowIndex(event, index, tileOrder.length);
        if (nextIndex < 0) return;
        event.preventDefault();
        state.tile = tileOrder[nextIndex];
        render();
        const target = host.querySelector('[data-tile="' + state.tile + '"]');
        if (target) target.focus();
      });
      host.appendChild(button);
    });
  }

  function initHeadShapes() {
    const host = $('head-shape-options');
    const labels = { circle: 'Circle', square: 'Square' };
    M.SHAPES.forEach(function (shape, index) {
      const button = document.createElement('button');
      button.type = 'button';
      button.className = 'shape-option';
      button.dataset.shape = shape;
      button.setAttribute('role', 'radio');
      const glyph = document.createElement('span');
      glyph.className = 'shape-glyph ' + shape;
      glyph.setAttribute('aria-hidden', 'true');
      const label = document.createElement('span');
      label.textContent = labels[shape];
      button.appendChild(glyph);
      button.appendChild(label);
      button.addEventListener('click', function () {
        state.headShape = shape;
        render();
      });
      button.addEventListener('keydown', function (event) {
        const nextIndex = arrowIndex(event, index, M.SHAPES.length);
        if (nextIndex < 0) return;
        event.preventDefault();
        state.headShape = M.SHAPES[nextIndex];
        render();
        const target = host.querySelector('[data-shape="' + state.headShape + '"]');
        if (target) target.focus();
      });
      host.appendChild(button);
    });
  }

  function initSlider(id) {
    const input = $(id);
    input.addEventListener('input', function () {
      state[id] = Number(input.value);
      paintHero();
      paintSpecimens();
      paintControls();
    });
  }

  function bindDirections() {
    const cards = Array.from(document.querySelectorAll('.direction-card'));
    function choose(next) {
      if (next !== state.direction) {
        // Geometry starts from the new direction's own recipe. Shared choices
        // (color, tile, corner softness) stay as the user set them.
        const preset = M.defaultsFor(next);
        state.direction = next;
        state.stroke = preset.stroke;
        state.head = preset.head;
        state.headShape = preset.headShape;
        state.echoes = preset.echoes;
      }
      render();
    }
    cards.forEach(function (button, index) {
      button.addEventListener('click', function () {
        choose(button.dataset.direction);
      });
      button.addEventListener('keydown', function (event) {
        const nextIndex = arrowIndex(event, index, directionOrder.length);
        if (nextIndex < 0) return;
        event.preventDefault();
        choose(directionOrder[nextIndex]);
        cards[nextIndex].focus();
      });
    });
  }

  function init() {
    initSwatches();
    initTiles();
    initHeadShapes();
    ['stroke', 'head', 'echoes', 'corner'].forEach(initSlider);
    bindDirections();

    $('reset').addEventListener('click', function () {
      Object.assign(state, M.DEFAULTS);
      render();
      say('Back to the starting settings.');
    });

    $('accent-hex').addEventListener('click', function () {
      const entered = window.prompt('Route light color — a hex value like #7FF1D4', state.accent);
      if (entered === null) return;
      const normalized = M.parseHex(entered);
      if (!normalized) {
        say('That is not a hex color. Try #FD4 or #7FF1D4.', true);
        return;
      }
      state.accent = normalized;
      render();
    });

    $('copy-svg').addEventListener('click', async function () {
      const svg = svgFor(state.direction);
      if (await copyText(svg)) {
        say('SVG copied. Paste it here to refine this version.');
      } else {
        say('Clipboard is unavailable here. Use Download SVG.', true);
      }
    });

    $('download-svg').addEventListener('click', function () {
      download('patternseeker-' + state.direction + '.svg', svgFor(state.direction));
      say('SVG download started.');
    });

    $('copy-settings').addEventListener('click', async function () {
      const summary = 'PatternSeeker icon settings: ' + JSON.stringify(state);
      if (await copyText(summary)) {
        say('Settings copied. Paste them here to resume from this version.');
      } else {
        say('Clipboard is unavailable here. Your browser may be blocking file-page copies.', true);
      }
    });

    // Web fonts affect the interface only, never the vector icons.
    if (document.fonts && document.fonts.ready) {
      document.fonts.ready.then(function () {
        render();
      });
    }
    render();
  }

  window.patternSeekerStudio = {
    getState: function () { return Object.assign({}, state); },
    setState: function (patch) {
      const next = Object.assign({}, patch || {});
      if (next.direction && next.direction !== state.direction) {
        Object.assign(state, M.defaultsFor(next.direction), { accent: state.accent, tile: state.tile, corner: state.corner });
      }
      Object.assign(state, next);
      if (!directionOrder.includes(state.direction)) Object.assign(state, M.defaultsFor(M.DEFAULTS.direction));
      state.echoes = Math.min(Number(state.echoes), echoLimit(state.direction));
      ['stroke', 'head', 'echoes', 'corner'].forEach(function (key) {
        state[key] = Math.min(M.LIMITS[key].max, Math.max(M.LIMITS[key].min, Number(state[key]) || M.DEFAULTS[key]));
      });
      state.accent = M.normalizeHex(state.accent);
      if (!M.TILES[state.tile]) state.tile = M.DEFAULTS.tile;
      if (!M.SHAPES.includes(state.headShape)) state.headShape = M.DIRECTION_DEFAULTS[state.direction].headShape;
      render();
    },
    getSvg: function () { return svgFor(state.direction, null, 'export'); }
  };

  if (document.readyState === 'loading') {
    document.addEventListener('DOMContentLoaded', init);
  } else {
    init();
  }
})();
