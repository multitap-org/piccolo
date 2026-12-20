// piccolo's QUICK MENU, the sidebar's first page during a game (docs/wasm.md): the game's
// "\u2630" opens it. piccolo says which tabs and buttons there are (its
// "schema" and "values" documents, as for SETTINGS) and what the game and its
// save states are (its "live" one). The menu is piccolo's own, with only the
// drawing here: it pauses the game, and what closes it there closes it here.

'use strict';

const piccolo_quick = {
  live: null,
  page: '',           // a page under the tab (IMAGE SETTINGS), "": the tab itself
  settings: false,    // the sidebar is open from here: "\u2039" comes back
  form: '',           // the page of rows drawn, and the schema it is from
  values_rev: 0,      // the values its rows show
  pictures: {},       // a slot's: { modified, url }
};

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
  return '<button type="button" class="item' + (row.key === 'quick:resume' ? ' primary' : '') + '" data-key="' + multitap_sidebar_escape(row.key) + '" title="' +
         multitap_sidebar_escape(row.help) + '"' + (off ? ' disabled' : '') + '>' + multitap_sidebar_escape(label) + '</button>';
}

function piccolo_quick_slots() {
  const live = piccolo_quick.live;
  let html = '<div class="slots">';
  let shown = null;
  for (const slot of live.slots) {
    const url = piccolo_quick_picture(slot);
    shown = slot.id === live.slot ? slot : shown;
    html += '<button type="button" class="slot' + (slot.id === live.slot ? ' on' : '') + '" data-slot="' + slot.id + '" aria-pressed="' + (slot.id === live.slot) +
            '" title="' + multitap_sidebar_escape(slot.label) + '">' + (url !== '' ? '<img src="' + url + '" alt="">' : '') + '<b>' + slot.id + '</b></button>';
  }
  html += '</div>';
  if (shown === null) {
    return html;
  }
  const url = piccolo_quick_picture(shown);
  html += '<div class="preview">' + (url !== '' ? '<img src="' + url + '" alt="">' : '') + '</div><div class="label">' + multitap_sidebar_escape(shown.label);
  if (shown.error !== undefined) {
    html += ' \u00b7 ' + multitap_sidebar_escape(shown.error);
  } else if (!shown.used) {
    html += ' \u00b7 ' + multitap_sidebar_escape(live.empty);
  } else if (shown.latest) {
    html += ' \u00b7 ' + multitap_sidebar_escape(live.latest);
  }
  return html + '</div>';
}

// A tab of buttons: GAME, SAVE STATES.
function piccolo_quick_items(page) {
  let html = '<li class="block">';
  if (page.id === 'states') {
    html += piccolo_quick_slots();
  }
  for (const section of page.sections) {
    if (section.rows.length === 0) {
      continue;
    }
    html += section.label !== '' ? '<div class="label">' + multitap_sidebar_escape(section.label) + '</div>' : '';
    for (const row of section.rows) {
      html += piccolo_quick_button(row, row.label);
    }
  }
  return html + '</li>';
}

function piccolo_quick_page() {
  for (const page of piccolo_settings.schema.quick) {
    if (page.id === piccolo_quick.page && page.parent === piccolo_quick.live.tab) {
      return page;
    }
  }
  for (const page of piccolo_settings.schema.quick) {
    if (page.id === piccolo_quick.live.tab) {
      return page;
    }
  }
  return piccolo_settings.schema.quick[0];
}

// The sidebar is on the menu (its other pages are FILES and SETTINGS).
function piccolo_quick_shown() {
  return multitap_sidebar.open && piccolo_settings.tab === 'quick';
}

// A tab, or the page under one (PICTURE SETTINGS).
function piccolo_quick_show(page, html) {
  const under = page.parent !== undefined;
  const tabs = [];
  for (const tab of piccolo_settings.schema.quick) {
    if (!under && tab.parent === undefined) {
      tabs.push({ id: tab.id, label: tab.label });
    }
  }
  multitap_sidebar_show({
    title: page.label, sub: piccolo_quick.live.game || piccolo_quick.live.core, back: under, action: null, side: !under,
    clear: under || page.id === 'picture',   // the picture in view while it changes, as in piccoletto
    tabs: tabs, tab: page.id, html: html, footer: '',
    links: [{ label: piccolo_web_text('web_pad_main_menu'), act: 'main' }, { label: piccolo_web_text('web_settings'), act: 'settings' },
            { label: piccolo_web_text('web_close'), act: 'close' }],
  });
}

// Rows with values (PICTURE, CORE SETTINGS, CONTROLS): SETTINGS' own. Made
// again only when the rows there are change, so a list that is open stays open.
function piccolo_quick_draw_form(page) {
  const form = page.id + '|' + piccolo_settings.schema_rev;
  piccolo_quick_show(page, null);
  if (form !== piccolo_quick.form) {
    const list = document.querySelector('#sidebar .ms-list');
    const scroll = page.id === piccolo_quick.form.split('|')[0] ? list.scrollTop : 0;
    piccolo_quick.form = form;
    piccolo_quick.values_rev = 0;
    list.textContent = '';
    piccolo_settings.rows = [];
    piccolo_settings.scope_rows = [];
    piccolo_settings_draw_page(list, page);
    list.scrollTop = scroll;
  }
  if (piccolo_quick.values_rev !== piccolo_settings.values_rev) {
    piccolo_quick.values_rev = piccolo_settings.values_rev;
    piccolo_settings_update();
  }
}

function piccolo_quick_draw() {
  if (piccolo_settings.question !== null) {
    return;   // piccolo asks something: that is in the sidebar
  }
  const there = piccolo_quick_is_open() && piccolo_quick.live.on_top === true && !piccolo_quick.settings && piccolo_settings.schema !== null &&
                piccolo_settings.values !== null && Array.isArray(piccolo_settings.schema.quick) && piccolo_settings.schema.quick.length > 0;
  if (!there) {
    if (piccolo_quick_shown()) {
      multitap_sidebar_set_open(false);
      piccolo_settings.tab = 'files';
    }
    return;
  }
  if (!piccolo_quick_shown()) {
    piccolo_settings.tab = 'quick';
    piccolo_quick.form = '';
    multitap_sidebar_forget();
    multitap_sidebar_set_open(true);
  }
  const page = piccolo_quick_page();
  if (page.form === true) {
    piccolo_quick_draw_form(page);
  } else {
    piccolo_quick.form = '';
    piccolo_quick_show(page, piccolo_quick_items(page));
  }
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
  piccolo_settings_send('run', 0, 'quick:tab', id);
}

function piccolo_quick_click(event) {
  const button = event.target.closest('[data-key], [data-slot], [data-tab], [data-act]');
  if (button === null || !piccolo_quick_shown()) {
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
  } else if (button.dataset.act === 'settings') {
    piccolo_quick.settings = true;
    piccolo_settings_open('settings');
    piccolo_quick_draw();
  } else if (button.dataset.act === 'main') {
    piccolo_quick_close();
    multitap_pad_press(17);
  } else if (button.dataset.act === 'close') {
    piccolo_quick_close();
  }
}

// "\u2039": the page under a tab goes back to it, and SETTINGS opened from here
// comes back from its first level.
function piccolo_quick_back() {
  if (piccolo_quick_shown()) {
    piccolo_quick.page = '';
    piccolo_quick_draw();
    return true;
  }
  if (!piccolo_quick.settings) {
    return false;
  }
  piccolo_quick.settings = false;
  piccolo_quick_tab(piccolo_quick.live.tab);   // (SETTINGS may have left SCOPE on GLOBAL, which isn't there)
  piccolo_quick_draw();
  return true;
}

// The sidebar's "\u2630" or its shade: from the menu, or SETTINGS opened from it,
// back to the game. False: neither was there.
function piccolo_quick_sidebar_close() {
  if (piccolo_settings_ask_close()) {
    return true;
  }
  if (!piccolo_quick_shown() && !piccolo_quick.settings) {
    return false;
  }
  if (piccolo_quick.settings) {
    piccolo_quick.settings = false;
    piccolo_files_set_open(false);
  }
  piccolo_quick_close();
  return true;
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
  const sidebar = document.getElementById('sidebar');
  sidebar.addEventListener('click', piccolo_quick_click);
  sidebar.addEventListener('keydown', function (event) {
    if (event.key === 'Escape') {
      piccolo_quick_sidebar_close();
    }
  });
  window.addEventListener('piccolo-language-change', piccolo_quick_draw);
}
