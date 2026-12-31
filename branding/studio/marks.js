/*
 * PatternSeeker icon studio — vector marks.
 * No dependencies, no network. buildIcon(config, uid) returns a complete SVG string.
 * The working canvas is always 512 x 512; the tile is inset 16 units on every side.
 */
(function (global) {
  'use strict';

  const TILES = {
    ink: { name: 'Deep ink', top: '#223B54', bottom: '#09121E' },
    midnight: { name: 'Midnight', top: '#232338', bottom: '#090A13' },
    slate: { name: 'Slate', top: '#334C61', bottom: '#162634' }
  };

  const ACCENTS = [
    { name: 'Mint', value: '#7FF1D4' },
    { name: 'Glacier', value: '#9AD4FF' },
    { name: 'Butter', value: '#FFE08F' },
    { name: 'Apricot', value: '#FFB38F' },
    { name: 'Rose', value: '#FF9DBB' },
    { name: 'Bone', value: '#F2EFE4' }
  ];

  const DIRECTIONS = {
    trace: {
      name: 'Trace',
      tagline: 'One route, found.',
      description: 'A single luminous stroke turns through the tile and lands on a bright point. The quietest direction, and the closest to the mod.'
    },
    orbit: {
      name: 'Orbit',
      tagline: 'Practice comes around.',
      description: 'A route that circles inward to its bright head. Each ring is another pass; together they become a spiral.'
    },
    weave: {
      name: 'Weave',
      tagline: 'Many attempts, one direction.',
      description: 'Older attempts fade behind three clear routes as they braid toward one square: the player’s icon, waiting at the end.'
    }
  };

  // Each direction has its own starting point. Color and tile are shared.
  const DIRECTION_DEFAULTS = {
    trace: { stroke: 30, head: 34, headShape: 'circle', echoes: 2 },
    orbit: { stroke: 30, head: 34, headShape: 'circle', echoes: 2 },
    weave: { stroke: 30, head: 36, headShape: 'square', echoes: 5 }
  };

  const SHARED_DEFAULTS = {
    direction: 'weave',
    corner: 92,
    accent: '#7FF1D4',
    tile: 'ink'
  };

  function defaultsFor(direction) {
    const d = DIRECTION_DEFAULTS[direction] ? direction : SHARED_DEFAULTS.direction;
    return Object.assign({}, SHARED_DEFAULTS, DIRECTION_DEFAULTS[d], { direction: d });
  }

  const DEFAULTS = defaultsFor('weave');

  const LIMITS = {
    stroke: { min: 16, max: 44, step: 1 },
    head: { min: 16, max: 46, step: 1 },
    echoes: { min: 0, max: 6, step: 1 },
    corner: { min: 32, max: 120, step: 1 }
  };

  const SHAPES = ['circle', 'square'];

  function clamp(value, min, max) {
    return Math.min(max, Math.max(min, value));
  }

  function parseHex(value) {
    let hex = String(value || '').trim();
    if (/^[0-9a-f]{3}$/i.test(hex) || /^[0-9a-f]{6}$/i.test(hex)) hex = '#' + hex;
    if (/^#[0-9a-f]{3}$/i.test(hex)) {
      hex = '#' + hex[1] + hex[1] + hex[2] + hex[2] + hex[3] + hex[3];
    }
    return /^#[0-9a-f]{6}$/i.test(hex) ? hex.toUpperCase() : null;
  }

  function normalizeHex(value) {
    return parseHex(value) || DEFAULTS.accent;
  }

  function hexToRgb(hex) {
    const clean = normalizeHex(hex);
    return {
      r: parseInt(clean.slice(1, 3), 16),
      g: parseInt(clean.slice(3, 5), 16),
      b: parseInt(clean.slice(5, 7), 16)
    };
  }

  function rgbToHex(rgb) {
    return '#' + [rgb.r, rgb.g, rgb.b].map(function (channel) {
      return clamp(Math.round(channel), 0, 255).toString(16).padStart(2, '0');
    }).join('').toUpperCase();
  }

  function mix(hexA, hexB, amount) {
    const a = hexToRgb(hexA);
    const b = hexToRgb(hexB);
    return rgbToHex({
      r: a.r + (b.r - a.r) * amount,
      g: a.g + (b.g - a.g) * amount,
      b: a.b + (b.b - a.b) * amount
    });
  }

  function round(value, places) {
    const factor = Math.pow(10, places || 1);
    return Math.round(value * factor) / factor;
  }

  function pointOnCircle(cx, cy, radius, degrees) {
    const rad = degrees * Math.PI / 180;
    return { x: cx + radius * Math.cos(rad), y: cy + radius * Math.sin(rad) };
  }

  /* ---------- Trace: one continuous drawn stroke ---------- */

  const TRACE_PATH = 'M 100 398 C 146 438 194 450 236 438 C 292 422 322 376 316 326 C 310 274 260 248 208 254 C 148 261 112 212 132 154 C 154 88 248 84 306 124 C 352 154 388 150 420 106';
  const TRACE_HEAD = { x: 420, y: 106 };

  function drawTrace(config, ids, accent, highlight) {
    const parts = [];
    for (let i = config.echoes; i >= 1; i -= 1) {
      const opacity = Math.max(0.07, 0.26 - (i - 1) * 0.06);
      const width = round(config.stroke * (1 - i * 0.09), 1);
      parts.push(
        '<path d="' + TRACE_PATH + '" transform="translate(' + (i * 15) + ' ' + (-i * 11) + ')"' +
        ' fill="none" stroke="' + accent + '" stroke-opacity="' + round(opacity, 2) + '"' +
        ' stroke-width="' + width + '" stroke-linecap="round" stroke-linejoin="round"/>'
      );
    }
    parts.push(
      '<path d="' + TRACE_PATH + '" fill="none" stroke="url(#' + ids.stroke + ')"' +
      ' stroke-width="' + config.stroke + '" stroke-linecap="round" stroke-linejoin="round"/>'
    );
    parts.push(drawHead(TRACE_HEAD.x, TRACE_HEAD.y, config.head, ids, 'url(#' + ids.dot + ')', 'url(#' + ids.tile + ')', config.headShape));
    return parts.join('\n      ');
  }

  /* ---------- Orbit: one route, wound inward ---------- */

  const ORBIT = {
    cx: 256,
    cy: 262,
    start: 145,
    span: 470,
    outer: 158,
    inner: 68,
    samples: 84
  };

  function spiralPath(offset) {
    const commands = [];
    for (let i = 0; i <= ORBIT.samples; i += 1) {
      const t = i / ORBIT.samples;
      const radius = ORBIT.outer + offset - (ORBIT.outer - ORBIT.inner) * t;
      const p = pointOnCircle(ORBIT.cx, ORBIT.cy, radius, ORBIT.start + ORBIT.span * t);
      commands.push((i === 0 ? 'M ' : 'L ') + round(p.x, 1) + ' ' + round(p.y, 1));
    }
    return commands.join(' ');
  }

  function drawOrbit(config, ids, accent, highlight) {
    const mainPath = spiralPath(0);
    const parts = [];
    for (let i = config.echoes; i >= 1; i -= 1) {
      const opacity = Math.max(0.07, 0.22 - (i - 1) * 0.055);
      const width = round(config.stroke * (0.74 - i * 0.07), 1);
      parts.push(
        '<path d="' + spiralPath(i * 13) + '" fill="none" stroke="' + accent + '"' +
        ' stroke-opacity="' + round(opacity, 2) + '" stroke-width="' + width + '"' +
        ' stroke-linecap="round" stroke-linejoin="round"/>'
      );
    }
    parts.push(
      '<path d="' + mainPath + '" fill="none" stroke="url(#' + ids.stroke + ')"' +
      ' stroke-width="' + config.stroke + '" stroke-linecap="round" stroke-linejoin="round"/>'
    );
    const head = pointOnCircle(ORBIT.cx, ORBIT.cy, ORBIT.inner, ORBIT.start + ORBIT.span);
    parts.push(drawHead(head.x, head.y, config.head, ids, 'url(#' + ids.dot + ')', 'url(#' + ids.tile + ')', config.headShape));
    return parts.join('\n      ');
  }

  /* ---------- Weave: braided routes converging on one point ---------- */

  const WEAVE = {
    startX: 86,
    endX: 410,
    endY: 190,
    spread: 132,
    turns: 1,
    samples: 54,
    phases: [-2.2, 0, 2.2]
  };

  function weaveSpine(t) {
    return 268 - 78 * t + 18 * Math.sin(Math.PI * t);
  }

  // attempt 0 is the bright front braid; 1 and up are earlier, fainter routes
  // that fan out behind it and settle onto the same arrival point.
  function weaveStrand(phase, attempt) {
    const layer = attempt || 0;
    const commands = [];
    for (let i = 0; i <= WEAVE.samples; i += 1) {
      const t = i / WEAVE.samples;
      const rest = Math.pow(1 - t, 1.5);
      const envelope = (WEAVE.spread + layer * 6) * rest;
      const y = weaveSpine(t) + envelope * Math.sin(phase + 2 * Math.PI * WEAVE.turns * t) +
        layer * 9 * Math.pow(1 - t, 1.65);
      const x = WEAVE.startX + (WEAVE.endX - WEAVE.startX) * t + layer * 12 * rest;
      commands.push((i === 0 ? 'M ' : 'L ') + round(x, 1) + ' ' + round(y, 1));
    }
    return commands.join(' ');
  }

  function drawWeave(config, ids, accent, highlight) {
    const parts = [];
    // Each earlier attempt is a fainter set of routes fanning out behind.
    // Far paths are thinner and quieter, so the front braid stays legible.
    for (let i = config.echoes; i >= 1; i -= 1) {
      const opacity = Math.max(0.06, 0.22 - (i - 1) * 0.032);
      const width = round(config.stroke * (0.82 - (i - 1) * 0.05), 1);
      WEAVE.phases.forEach(function (phase) {
        parts.push(
          '<path d="' + weaveStrand(phase, i) + '" fill="none" stroke="' + accent + '"' +
          ' stroke-opacity="' + round(opacity, 2) + '" stroke-width="' + width + '"' +
          ' stroke-linecap="round" stroke-linejoin="round"/>'
        );
      });
    }
    WEAVE.phases.forEach(function (phase, index) {
      const outer = index !== 1;
      parts.push(
        '<path d="' + weaveStrand(phase) + '" fill="none" stroke="url(#' + ids.stroke + ')"' +
        ' stroke-opacity="' + (outer ? 0.94 : 1) + '"' +
        ' stroke-width="' + (outer ? round(config.stroke * 0.9, 1) : config.stroke) + '"' +
        ' stroke-linecap="round" stroke-linejoin="round"/>'
      );
    });
    parts.push(drawHead(WEAVE.endX, WEAVE.endY, config.head, ids, 'url(#' + ids.dot + ')', 'url(#' + ids.tile + ')', config.headShape));
    return parts.join('\n      ');
  }

  /* ---------- Shared pieces ---------- */

  function drawHead(x, y, radius, ids, dotFill, tileFill, shape) {
    const gap = Math.max(7, round(radius * 0.26, 1));
    if (shape === 'square') {
      // A softly rounded cube, the Geometry Dash player icon, arrives at the end.
      // The outer square is tile-colored to make a clean gap around the routes.
      const outer = round(radius + gap, 1);
      const inner = round(radius, 1);
      return (
        '<rect x="' + round(x - outer, 1) + '" y="' + round(y - outer, 1) + '" width="' + round(outer * 2, 1) + '" height="' + round(outer * 2, 1) + '" rx="' + round(outer * 0.24, 1) + '" fill="' + tileFill + '"/>' +
        '<rect x="' + round(x - inner, 1) + '" y="' + round(y - inner, 1) + '" width="' + round(inner * 2, 1) + '" height="' + round(inner * 2, 1) + '" rx="' + round(inner * 0.24, 1) + '" fill="' + dotFill + '"/>'
      );
    }
    return (
      '<circle cx="' + round(x, 1) + '" cy="' + round(y, 1) + '" r="' + round(radius + gap, 1) + '" fill="' + tileFill + '"/>' +
      '<circle cx="' + round(x, 1) + '" cy="' + round(y, 1) + '" r="' + radius + '" fill="' + dotFill + '"/>'
    );
  }

  function gradientStops(points) {
    return points.map(function (stop) {
      return '<stop offset="' + stop[0] + '" stop-color="' + stop[1] + '"' +
        (stop[2] === undefined ? '' : ' stop-opacity="' + stop[2] + '"') + '/>';
    }).join('');
  }

  function buildIcon(input, uid) {
    const requested = Object.assign({}, input || {});
    const direction = DIRECTION_DEFAULTS[requested.direction] ? requested.direction : SHARED_DEFAULTS.direction;
    const config = Object.assign({}, defaultsFor(direction), requested, { direction: direction });
    if (!SHAPES.includes(config.headShape)) config.headShape = DIRECTION_DEFAULTS[direction].headShape;
    const accent = normalizeHex(config.accent);
    const highlight = mix(accent, '#FFFFFF', 0.34);
    const tile = TILES[config.tile] || TILES.ink;
    const id = String(uid || 'ps').replace(/[^a-zA-Z0-9_-]/g, '-');
    const ids = {
      tile: id + '-tile',
      stroke: id + '-stroke',
      dot: id + '-dot',
      clip: id + '-clip'
    };

    const strokeGradients = {
      trace: { x1: 100, y1: 398, x2: 420, y2: 106, stops: [[0, accent, 0.34], [0.42, accent, 0.96], [1, highlight, 1]] },
      orbit: { x1: 127, y1: 353, x2: 255, y2: 196, stops: [[0, accent, 0.24], [0.46, accent, 0.9], [1, highlight, 1]] },
      weave: { x1: 86, y1: 268, x2: 410, y2: 190, stops: [[0, accent, 0.32], [0.48, accent, 0.96], [1, highlight, 1]] }
    };
    const sg = strokeGradients[config.direction] || strokeGradients.trace;

    let mark;
    if (config.direction === 'orbit') {
      mark = drawOrbit(config, ids, accent, highlight);
    } else if (config.direction === 'weave') {
      mark = drawWeave(config, ids, accent, highlight);
    } else {
      mark = drawTrace(config, ids, accent, highlight);
    }

    return [
      '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 512 512" width="512" height="512" aria-hidden="true" focusable="false">',
      '  <defs>',
      '    <linearGradient id="' + ids.tile + '" gradientUnits="userSpaceOnUse" x1="48" y1="14" x2="466" y2="498">',
      '      <stop offset="0" stop-color="' + tile.top + '"/>',
      '      <stop offset="1" stop-color="' + tile.bottom + '"/>',
      '    </linearGradient>',
      '    <linearGradient id="' + ids.stroke + '" gradientUnits="userSpaceOnUse" x1="' + sg.x1 + '" y1="' + sg.y1 + '" x2="' + sg.x2 + '" y2="' + sg.y2 + '">',
      '      ' + gradientStops(sg.stops),
      '    </linearGradient>',
      '    <linearGradient id="' + ids.dot + '" x1="0" y1="0" x2="0.35" y2="1">',
      '      ' + gradientStops([[0, highlight], [1, accent]]),
      '    </linearGradient>',
      '    <clipPath id="' + ids.clip + '"><rect x="16" y="16" width="480" height="480" rx="' + config.corner + '"/></clipPath>',
      '  </defs>',
      '  <rect x="16" y="16" width="480" height="480" rx="' + config.corner + '" fill="url(#' + ids.tile + ')"/>',
      '  <g clip-path="url(#' + ids.clip + ')">',
      '      ' + mark,
      '  </g>',
      '  <rect x="18" y="18" width="476" height="476" rx="' + Math.max(0, config.corner - 2) + '" fill="none" stroke="#FFFFFF" stroke-opacity="0.09" stroke-width="3"/>',
      '</svg>'
    ].join('\n');
  }

  global.PatternSeekerMarks = {
    buildIcon: buildIcon,
    DEFAULTS: DEFAULTS,
    DIRECTION_DEFAULTS: DIRECTION_DEFAULTS,
    defaultsFor: defaultsFor,
    SHAPES: SHAPES,
    LIMITS: LIMITS,
    TILES: TILES,
    ACCENTS: ACCENTS,
    DIRECTIONS: DIRECTIONS,
    parseHex: parseHex,
    normalizeHex: normalizeHex,
    mix: mix
  };
})(window);
