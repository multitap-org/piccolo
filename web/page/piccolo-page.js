// piccolo's page in the browser (docs/wasm.md): what's only piccolo's. The
// start (threads, its folder on OPFS, the module) is frontends-common's
// web/multitap-page.js and multitap-storage.js, the sidebar its
// multitap-sidebar.js, with the FILES of piccolo-files.js
// and the SETTINGS of piccolo-settings.js. This adds
// opening games (OPEN GAME, drag and drop).

'use strict';

function piccolo_page_files() {
  const input = document.getElementById('file');
  // OPEN GAME, the sidebar's main button.
  document.getElementById('sidebar').addEventListener('click', function (event) {
    if (event.target.closest('[data-act="open"]') !== null) {
      input.click();
    }
  });
  input.addEventListener('change', function () {
    if (input.files.length > 0) {
      piccolo_files_out_of_the_way();
      multitap_page_open(input.files[0]);
    }
    input.value = '';
  });
  // Drops anywhere on the page. Capture phase, so this runs before SDL's own
  // handler (which would only put the file in /tmp/filedrop).
  let depth = 0;
  window.addEventListener('dragenter', function (event) {
    event.preventDefault();
    depth++;
    document.body.classList.add('dragging');
  }, true);
  window.addEventListener('dragleave', function () {
    depth = Math.max(0, depth - 1);
    if (depth === 0) {
      document.body.classList.remove('dragging');
    }
  }, true);
  window.addEventListener('dragover', function (event) { event.preventDefault(); }, true);
  window.addEventListener('drop', function (event) {
    event.preventDefault();
    event.stopPropagation();
    depth = 0;
    document.body.classList.remove('dragging');
    if (event.dataTransfer.files.length === 0) {
      return;
    }
    // On the sidebar's FILES: into the folder it shows. Elsewhere: play it.
    if (piccolo_files_shown() && document.getElementById('sidebar').contains(event.target)) {
      piccolo_files_upload(Array.from(event.dataTransfer.files));
    } else {
      multitap_page_open(event.dataTransfer.files[0]);
    }
  }, true);
}

// The sidebar behind the bar's "\u2630", and the icons (frontends-common's
// multitap-sidebar.js). During a game, "\u2630" opens the quick menu
// (piccolo-quick.js), or with an older piccolo.wasm the small menu with
// piccolo's menus, FILES and SETTINGS (multitap_pad_start's option menu).
function piccolo_page_sidebar_start() {
  multitap_sidebar_start({
    icons: 'strip-icons', game_icons: 'game-icons', stage: 'stage', sidebar: 'sidebar',
    on_open: function () {
      if (piccolo_quick_is_open()) {   // under a widget of piccolo's: back to the game
        piccolo_quick_close();
      } else {
        piccolo_files_set_open(true);
      }
    },
    on_close: function () {
      if (!piccolo_quick_sidebar_close()) {
        piccolo_files_set_open(false);
      }
    },
    on_back: piccolo_settings_back,
    on_menu: function () {
      if (!piccolo_quick_open()) {
        multitap_pad_menu_toggle();
      }
    },
  });
  multitap_hud_start({ title: '', storage_key: 'piccolo-hud-place-', on_toggle: piccolo_hud_toggle });
  document.getElementById('ms-open').hidden = true;   // until there are files (piccolo_files_start)
  const titles = [['#ms-pad', 'web_pad_title'], ['#ms-game-pad', 'web_pad_title'], ['#ms-full', 'web_fullscreen_title'],
                  ['#ms-game-full', 'web_fullscreen_title'], ['#ms-open', 'web_files_title'], ['#ms-game-menu', 'web_menu'],
                  ['#sidebar .close', 'web_files_close']];
  for (const [selector, key] of titles) {
    const element = document.querySelector(selector);
    if (element !== null) {   // (no full screen on an iPhone)
      element.dataset.i18nTitle = key;
    }
  }
  piccolo_web_apply_language(piccolo_web_language);
}

// The page as before, kept for scripts that call it (tests).
function piccolo_page_open(file) {
  return multitap_page_open(file);
}

function piccolo_page_start() {
  // In a frame (the home page's demo game), the strip's links leave the frame.
  if (window.top !== window) {
    for (const link of document.querySelectorAll('#strip a')) {
      link.target = '_top';
    }
  }
  // The dev channel says so, with its commit; a release says nothing.
  const dev = document.body.dataset.channel === 'dev';
  if (dev) {
    document.getElementById('channel').hidden = false;
  }
  multitap_page_start({
    name: 'piccolo',
    title: 'PICCOLO',
    // piccolo's folder is OPFS's root (where its first browser builds kept
    // it); piccoletto's folder there is piccoletto's. cache/: extracted
    // archives, made again when needed.
    opfs_folder: '',
    skipped: ['cache', 'piccoletto'],
    sw: '../sw.js',
    sw_scope: '../',
    // The release's list of every core's piccolo.wasm (web/package.sh): this
    // build's proof that it's official (frontends-common net_build.h).
    build_list: '../wasm.sha256',
    started: function () {
      piccolo_page_files();
      piccolo_settings_start();
      piccolo_quick_start();
      piccolo_files_start();
      piccolo_page_open_linked_game();
      piccolo_page_invite();
      piccolo_page_join();
    },
  });
}

// A game named in the page's link (?game=../games/name.gb), from this same
// site only: get-piccolo.app's home page plays its demo game this way, in a
// frame. It opens once piccolo is running, like a dropped file.
async function piccolo_page_open_linked_game() {
  const wanted = new URLSearchParams(location.search).get('game');
  if (wanted === null) {
    return;
  }
  const url = new URL(wanted, location.href);
  if (url.origin !== location.origin) {
    console.log('piccolo: not opening ' + url.href + ', it is not on this site');
    return;
  }
  try {
    const response = await fetch(url);
    if (!response.ok) {
      throw new Error(response.status + ' ' + response.statusText);
    }
    const name = decodeURIComponent(url.pathname.split('/').pop());
    multitap_page_open(new File([await response.blob()], name));
  } catch (error) {
    console.log('piccolo: could not open ' + url.href + ': ' + error.message);
  }
}

// #join=<room>.<token>[&b=<beacon>]: the beacon's join page sends a netplay
// LINK room's guests to this core's page with it. piccolo opens JOIN with it
// (the token goes nowhere but to piccolo), and the hash is cleared so a
// reload doesn't join again.
function piccolo_page_join() {
  const join = /^#join=([a-z2-7]{13})\.([a-z2-7]{26})(&b=[a-z0-9.:-]{1,253})?$/i.exec(location.hash);
  if (join === null || typeof Module._piccolo_web_join !== 'function') {
    return;
  }
  // As piccolo's own link, which its links take (piccolo://join/<room>#<token>).
  const link = 'piccolo://join/' + join[1] + '#' + join[2] + (join[3] || '');
  history.replaceState(null, '', location.pathname + location.search);
  const timer = setInterval(function () {
    if (Module.ccall('piccolo_web_join', 'number', ['string'], [link]) === 1) {
      clearInterval(timer);
    }
  }, 250);
}

// ?invite (with ?game, in a frame of this same site): piccolo makes a guest
// link once the game runs (two players, beside port 1) and the page that holds
// the frame gets it with its QR, as { piccolo_invite: link, qr: "0101/1100/..." }.
// The home page's TRY NOW opens piccoletto beside it with that link, joined as
// a guest, and shows the QR for a phone to join as the other.
function piccolo_page_invite() {
  if (!new URLSearchParams(location.search).has('invite') || window.parent === window ||
      typeof Module._piccolo_web_invite !== 'function') {
    return;
  }
  let armed = false;   // piccolo took the ask (not before main() runs: asked again)
  const asked = Date.now();
  const timer = setInterval(function () {
    armed = armed || Module.ccall('piccolo_web_invite', 'number', [], []) === 1;
    const link = armed ? Module.ccall('piccolo_web_invite_link', 'string', [], []) : '';
    if (link !== '') {
      clearInterval(timer);
      const qr = Module.ccall('piccolo_web_invite_qr', 'string', [], []);
      window.parent.postMessage({ piccolo_invite: link, qr: qr }, location.origin);
    } else if (Date.now() - asked > 60000) {
      clearInterval(timer);
      console.log('piccolo: no guest link for the invite after a minute');
    }
  }, 500);
}

// ---- The theme: piccolo's own (the one chosen in its settings) on the page ----

const PICCOLO_PAGE_THEME_KEY = 'piccolo-page-theme';

// The page tokens piccolo_page_theme sets (and clears for BLUE): web/site's
// site.css names, from the theme's UI colors.
const PICCOLO_PAGE_THEME_TOKENS = [
  ['--bg', 'field'], ['--band', 'window'], ['--card', 'window'], ['--card-on-band', 'field'], ['--text', 'text'],
  ['--muted', 'text_disabled'], ['--shadow', 'window_dark'], ['--edge', 'window_light'], ['--grid', 'button'],
  ['--accent', 'highlight'], ['--on-accent', 'text_highlight'], ['--heading-accent', 'section'], ['--link', 'section'],
  ['--code-bg', 'window_dark'], ['--override-core', 'override_core'], ['--override-folder', 'override_folder'],
  ['--override-game', 'override_game'],
];

// Sets (or, with null, clears) the page's colors. Everything it sets is a
// property on <html>, so clearing is removing them: BLUE is "none set", the
// look the page always had (site.css, light scheme included).
function piccolo_page_theme_set(theme) {
  const root = document.documentElement.style;
  const names = ['color-scheme', '--stage'];
  for (const [name] of PICCOLO_PAGE_THEME_TOKENS) {
    names.push(name);
  }
  for (const property of Array.from(root)) {
    if (property.startsWith('--pad-')) {
      names.push(property);
    }
  }
  for (const name of names) {
    root.removeProperty(name);
  }
  const meta = document.querySelector('meta[name="theme-color"]');
  if (theme === null || typeof theme !== 'object' || typeof theme.ui !== 'object') {
    if (meta !== null) {
      meta.content = '#2A4068';   // site.css's --band
    }
    return;
  }
  for (const [name, key] of PICCOLO_PAGE_THEME_TOKENS) {
    if (typeof theme.ui[key] === 'string') {
      root.setProperty(name, theme.ui[key]);
    }
  }
  root.setProperty('color-scheme', 'dark');
  // The pad: its colors (pad_dpad -> --pad-dpad, pad_a_held -> --pad-a-held...).
  const pad = typeof theme.pad === 'object' && theme.pad !== null ? theme.pad : {};
  for (const key of Object.keys(pad)) {
    root.setProperty('--pad-' + key.replace(/_/g, '-'), pad[key]);
  }
  // Its opacities: the look's [fill, border, labels, background], 0..1.
  if (Array.isArray(theme.look) && theme.look.length === 4) {
    const names = ['--pad-fill', '--pad-border-opacity', '--pad-labels', '--pad-bg-opacity'];
    for (let i = 0; i < 4; i++) {
      root.setProperty(names[i], theme.look[i] * 100 + '%');
    }
    if (typeof pad.background === 'string') {
      // The stage's empty space: the same background and level as the pad's.
      root.setProperty('--stage', 'color-mix(in srgb, ' + pad.background + ' ' + theme.look[3] * 100 + '%, #000)');
    }
  }
  if (meta !== null && typeof theme.ui.bar === 'string') {
    meta.content = theme.ui.bar;
  }
}

// What piccolo (C++) calls when its theme changes, and once at start. `json`
// is a string:
//   null (or "null")  BLUE, the built-in theme: the page's own look
//   { "ui":   { "field", "window", "window_dark", "window_light", "button", "highlight", "text",
//               "text_disabled", "text_highlight", "section", "bar", "override_core", "override_folder", "override_game": "#RRGGBB", ... },
//     "pad":  { "background", "dpad", "dpad_held", "a", "a_held", "a_text", "b", ... "x", "y",
//               "shoulder", "stick", "center" (each with _held and _text), "border": "#RRGGBB" },
//     "look": [fill, border, labels, background] }   // 0..1: the theme's pad levels
// Remembered (localStorage) and applied at the next visit's start
// (piccolo_page_theme_apply_stored), before the module is loaded.
function piccolo_page_theme(json) {
  let theme = null;
  try {
    theme = typeof json === 'string' ? JSON.parse(json) : json;
  } catch (error) {
    console.log('piccolo_page_theme: ' + error.message);
    return;
  }
  piccolo_page_theme_set(theme);
  try {
    if (theme === null || theme === undefined) {
      localStorage.removeItem(PICCOLO_PAGE_THEME_KEY);
    } else {
      localStorage.setItem(PICCOLO_PAGE_THEME_KEY, JSON.stringify(theme));
    }
  } catch (error) {
    // Not remembered: the next visit starts in BLUE until piccolo says.
  }
}

function piccolo_page_theme_apply_stored() {
  try {
    const stored = localStorage.getItem(PICCOLO_PAGE_THEME_KEY);
    if (stored !== null) {
      piccolo_page_theme_set(JSON.parse(stored));
    }
  } catch (error) {
    // Nothing stored, or unreadable: BLUE.
  }
}
