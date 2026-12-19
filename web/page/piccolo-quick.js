// piccolo's QUICK MENU as a web menu over the picture (docs/wasm.md): the game's
// "\u2630" opens it. piccolo says which tabs and buttons there are (its
// "schema" and "values" documents, as for SETTINGS) and what the game and its
// save states are (its "live" one). The menu is piccolo's own, with only the
// drawing here: it pauses the game, and what closes it there closes it here.

'use strict';

const piccolo_quick = {
  live: null,
  page: '',           // a page under the tab (IMAGE SETTINGS), "": the tab itself
  settings: false,    // the sidebar is open from here: "\u2039" comes back
  html: '',           // as last drawn
  values_rev: 0,      // the values PICTURE's rows show
  pictures: {},       // a slot's: { modified, url }
};

function piccolo_quick_escape(text) {
  return String(text).replace(/[&<>"']/g, function (c) { return '&#' + c.charCodeAt(0) + ';'; });
}

function piccolo_quick_is_open() {
  return piccolo_quick.live !== null && piccolo_quick.live.running === true && piccolo_quick.live.open === true;
}

// "\u2630" during a game. False: this piccolo has no QUICK MENU for the page.
function piccolo_quick_open() {
  if (piccolo_settings_revision('live') === 0) {
    return false;
  }
  piccolo_settings_send('run', 0, 'quick:open', '');
  return true;
}

function piccolo_quick_close() {
  piccolo_settings_send('run', 0, 'quick:closed', '');
  document.getElementById('canvas').focus();
}

// --- drawing ------------------------------------------------------------------

// A slot's picture, from the file piccolo wrote next to its state.
function piccolo_quick_picture(slot) {
  if (slot.picture === undefined) {
    return '';
  }
  const known = piccolo_quick.pictures[slot.id];
  if (known !== undefined && known.modified === slot.modified && known.path === slot.picture) {
    return known.url;
  }
  if (known !== undefined) {
    URL.revokeObjectURL(known.url);
    delete piccolo_quick.pictures[slot.id];
  }
  try {
    const url = URL.createObjectURL(new Blob([new Uint8Array(Module.FS.readFile(slot.picture))], { type: 'image/png' }));
    piccolo_quick.pictures[slot.id] = { path: slot.picture, modified: slot.modified, url: url };
    return url;
  } catch (error) {
    return '';   // being written: the next change brings it
  }
}

function piccolo_quick_button(row, label) {
  const value = piccolo_settings.values.values[row.key];
  const off = value !== undefined && value.enabled === false;
  return '<button type="button" class="item' + (row.key === 'quick:resume' ? ' primary' : '') + '" data-key="' + piccolo_quick_escape(row.key) + '" title="' +
         piccolo_quick_escape(row.help) + '"' + (off ? ' disabled' : '') + '>' + piccolo_quick_escape(label) + '</button>';
}

function piccolo_quick_slots() {
  const live = piccolo_quick.live;
  let html = '<div class="slots">';
  let shown = null;
  for (const slot of live.slots) {
    const url = piccolo_quick_picture(slot);
    shown = slot.id === live.slot ? slot : shown;
    html += '<button type="button" class="slot' + (slot.id === live.slot ? ' on' : '') + '" data-slot="' + slot.id + '" aria-pressed="' + (slot.id === live.slot) +
            '" title="' + piccolo_quick_escape(slot.label) + '">' + (url !== '' ? '<img src="' + url + '" alt="">' : '') + '<b>' + slot.id + '</b></button>';
  }
  html += '</div>';
  if (shown === null) {
    return html;
  }
  const url = piccolo_quick_picture(shown);
  html += '<div class="preview">' + (url !== '' ? '<img src="' + url + '" alt="">' : '') + '</div><div class="label">' + piccolo_quick_escape(shown.label);
  if (shown.error !== undefined) {
    html += ' \u00b7 ' + piccolo_quick_escape(shown.error);
  } else if (!shown.used) {
    html += ' \u00b7 ' + piccolo_quick_escape(live.empty);
  } else if (shown.latest) {
    html += ' \u00b7 ' + piccolo_quick_escape(live.latest);
  }
  return html + '</div>';
}

// A tab of rows with values (PICTURE, CORE SETTINGS, CONTROLS): drawn as SETTINGS', made again only when
// the rows there are change, so a list that is open stays open.
function piccolo_quick_is_form(page) {
  return page.form === true;
}

function piccolo_quick_draw_form(menu, page) {
  const list = piccolo_settings_element('ul', 'ms-list');
  piccolo_settings.rows = [];
  piccolo_settings.scope_rows = [];
  piccolo_settings_draw_page(list, page);
  menu.querySelector('.form').appendChild(list);
}

function piccolo_quick_body(page) {
  const back = page.parent !== undefined ? '<button type="button" class="back" data-act="back" aria-label="' + piccolo_quick_escape(piccolo_settings.schema.quick.find(function (p) { return p.id === page.parent; }).label) + '">\u2039</button>' : '';
  let html = '<h3>' + back + piccolo_quick_escape(page.label) + '</h3><div class="sub">' + piccolo_quick_escape(piccolo_quick.live.game || piccolo_quick.live.core) +
             '</div>';
  if (piccolo_quick_is_form(page)) {
    return html + '<div class="form" data-schema="' + piccolo_settings.schema_rev + '"></div>';
  }
  html += '<div class="items">';
  if (page.id === 'states') {
    html += piccolo_quick_slots();
  }
  for (const section of page.sections) {
    if (section.rows.length === 0) {
      continue;
    }
    html += section.label !== '' ? '<div class="label">' + piccolo_quick_escape(section.label) + '</div>' : '';
    for (const row of section.rows) {
      html += piccolo_quick_button(row, row.label);
    }
  }
  return html + '</div>';
}

function piccolo_quick_tab_button(attribute, label, selected) {
  return '<button type="button" ' + attribute + (selected !== null ? ' role="tab" aria-selected="' + selected + '"' : '') + '>' + piccolo_quick_escape(label) + '</button>';
}

function piccolo_quick_page() {
  for (const page of piccolo_settings.schema.quick) {
    if (page.id === piccolo_quick.page && page.parent === piccolo_quick.live.tab) {
      return page;
    }
  }
  for (const page of piccolo_settings.schema.quick) {
    if (page.id === piccolo_quick.live.tab && page.native !== true) {
      return page;
    }
  }
  return piccolo_settings.schema.quick[0];
}

function piccolo_quick_draw() {
  const menu = document.getElementById('quick-menu');
  const shown = piccolo_quick_is_open() && piccolo_quick.live.on_top === true && !piccolo_quick.settings && piccolo_settings.schema !== null &&
                piccolo_settings.values !== null && Array.isArray(piccolo_settings.schema.quick) && piccolo_settings.schema.quick.length > 0;
  let html = '';
  if (shown) {
    const open = piccolo_quick_page();
    html = '<div class="' + (open.parent !== undefined ? 'clear' : 'dim') + '" data-act="close"></div><div class="panel' +
           (open.parent !== undefined ? ' beside' : '') + '"><nav class="tabs" role="tablist">';
    for (const page of piccolo_settings.schema.quick) {
      if (page.parent === undefined) {
        html += piccolo_quick_tab_button('data-tab="' + piccolo_quick_escape(page.id) + '"', page.label, page === open || page.id === open.parent);
      }
    }
    html += '<span class="space"></span>' + piccolo_quick_tab_button('data-act="main"', piccolo_web_text('web_pad_main_menu'), null) +
            piccolo_quick_tab_button('data-act="settings"', piccolo_web_text('web_settings'), null) +
            piccolo_quick_tab_button('data-act="close"', piccolo_web_text('web_close'), null) + '</nav><div class="body">' + piccolo_quick_body(open) + '</div></div>';
  }
  if (html !== piccolo_quick.html) {
    const body = menu.querySelector('.body');
    const scroll = body !== null ? body.scrollTop : 0;
    piccolo_quick.html = html;
    menu.innerHTML = html;
    if (shown) {
      if (piccolo_quick_is_form(piccolo_quick_page())) {
        piccolo_quick_draw_form(menu, piccolo_quick_page());
        piccolo_quick.values_rev = 0;
      }
      menu.querySelector('.body').scrollTop = scroll;
    }
  }
  if (shown && piccolo_quick_is_form(piccolo_quick_page()) && piccolo_quick.values_rev !== piccolo_settings.values_rev) {
    piccolo_quick.values_rev = piccolo_settings.values_rev;
    piccolo_settings_update();
  }
  menu.hidden = !shown;
}

// --- what a press does -----------------------------------------------------------

function piccolo_quick_row(key) {
  for (const section of piccolo_quick_page().sections) {
    for (const row of section.rows) {
      if (row.key === key) {
        return row;
      }
    }
  }
  return null;
}

function piccolo_quick_press(key) {
  const row = piccolo_quick_row(key);
  if (row === null || (row.confirm !== undefined && !window.confirm(row.confirm))) {
    return;
  }
  if (!key.startsWith('state:')) {
    piccolo_settings_send('run', 0, key, '');
    return;
  }
  // The slot goes with the name it was shown with: piccolo refuses if it has another state by now.
  const live = piccolo_quick.live;
  const slot = live.slots.find(function (s) { return s.id === live.slot; });
  if (key === 'state:save' && slot.used && !window.confirm(live.replace + '\n' + slot.label)) {
    return;
  }
  piccolo_settings_send('run', slot.id, key, slot.label);
}

// Does the row open a page under its tab? Then it is there.
function piccolo_quick_open_page(key) {
  const quick = piccolo_settings.schema.quick;
  const page = Array.isArray(quick) ? quick.find(function (p) { return p.opens === key; }) : undefined;
  if (page === undefined) {
    return false;
  }
  piccolo_quick.page = page.id;
  piccolo_quick_draw();
  return true;
}

function piccolo_quick_tab(id) {
  const page = piccolo_settings.schema.quick.find(function (p) { return p.id === id; });
  piccolo_settings_send('run', 0, 'quick:tab', id);
  if (page !== undefined && page.native === true) {   // not here yet: piccolo's own menu, at that tab
    document.getElementById('canvas').focus();
  }
}

function piccolo_quick_click(event) {
  const button = event.target.closest('[data-key], [data-slot], [data-tab], [data-act]');
  if (button === null) {
    return;
  }
  if (button.dataset.key !== undefined) {
    piccolo_quick_press(button.dataset.key);
  } else if (button.dataset.slot !== undefined) {
    piccolo_settings_send('run', Number(button.dataset.slot), 'state:pick', '');
  } else if (button.dataset.tab !== undefined) {
    piccolo_quick.page = '';
    piccolo_quick_tab(button.dataset.tab);
    piccolo_quick_draw();
  } else if (button.dataset.act === 'back') {
    piccolo_quick.page = '';
    piccolo_quick_draw();
  } else if (button.dataset.act === 'settings') {
    piccolo_quick.settings = true;
    piccolo_settings_open('settings');
    piccolo_quick_draw();
  } else if (button.dataset.act === 'main') {
    piccolo_quick_close();
    multitap_pad_press(17);
  } else {
    piccolo_quick_close();
  }
}

// SETTINGS opened from here: "\u2039" on its first level comes back, "\u00d7" goes to the game.
function piccolo_quick_back() {
  if (!piccolo_quick.settings) {
    return false;
  }
  piccolo_quick.settings = false;
  piccolo_files_set_open(false);
  piccolo_quick_tab(piccolo_quick.live.tab);   // (SETTINGS may have left SCOPE on GLOBAL, which isn't there)
  piccolo_quick_draw();
  return true;
}

function piccolo_quick_sidebar_closed() {
  if (piccolo_quick.settings) {
    piccolo_quick.settings = false;
    piccolo_quick_close();
  }
}

// Every poll: what piccolo says now.
function piccolo_quick_refresh() {
  const was_open = piccolo_quick_is_open();
  if (piccolo_settings_read('live')) {
    piccolo_quick.live = piccolo_settings.live;
  }
  const open = piccolo_quick_is_open();
  piccolo_quick.page = open ? piccolo_quick.page : '';
  if (was_open && !open && piccolo_quick.settings) {   // closed there (the game ended): SETTINGS goes too
    piccolo_quick.settings = false;
    piccolo_files_set_open(false);
  }
  if (open) {
    piccolo_settings_read('schema');
    piccolo_settings_read('values');
  }
  if (open || was_open) {
    piccolo_quick_draw();
  }
}

function piccolo_quick_start() {
  const menu = document.getElementById('quick-menu');
  menu.addEventListener('click', piccolo_quick_click);
  // The keys pressed in it are its own (SDL listens on the window); Escape goes back to the game.
  for (const type of ['keydown', 'keyup', 'keypress']) {
    menu.addEventListener(type, function (event) {
      event.stopPropagation();
      if (type === 'keydown' && event.key === 'Escape') {
        piccolo_quick_close();
      }
    });
  }
  window.addEventListener('piccolo-language-change', piccolo_quick_draw);
}
