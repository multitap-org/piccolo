// SETTINGS in piccolo's sidebar (docs/wasm.md): piccolo's own settings, drawn
// by the page. The page knows none of them: piccolo says which pages, rows,
// values and rules there are (its "schema" and "values" documents, in its own
// language), and the page sends back what was pressed. Without them (an older
// piccolo.wasm) the sidebar has FILES alone.

'use strict';

const PICCOLO_WEB_DOCUMENT = { schema: 0, values: 1, live: 2 };
const PICCOLO_WEB_COMMAND = { set: 0, reset: 1, reset_page: 2, set_scope: 3, run: 4 };
const PICCOLO_WEB_SCOPE = { global: 0, core: 1, folder: 2, game: 3 };
const PICCOLO_SETTINGS_POLL_MS = 100;   // and no more sets than this from a slider

const piccolo_settings = {
  tab: 'files',       // what the sidebar is on: 'files', 'recent', 'settings', or 'quick' (piccolo-quick.js)
  page: '',           // the settings page open ('': their list)
  folder: null,       // the folder being chosen: { row, at }
  told: '',           // the page piccolo knows it is on: some have their rows only while they are up
  question: null,     // what piccolo asks, drawn over everything else (its "live" document)
  answers: [],        // its buttons
  asked_open: true,   // was the sidebar open before that question?
  went: 0,            // live.go: the last page piccolo asked for
  schema: null,
  values: null,
  schema_rev: 0,
  values_rev: 0,
  live: null,         // what the game is doing (piccolo-quick.js)
  live_rev: 0,
  drawn_schema: 0,    // the revisions the sidebar shows (the quick menu reads them too)
  drawn_values: 0,
  rows: [],           // the page's, as drawn: { row, update }
  scope_rows: [],     // what else follows the values: functions
};

function piccolo_settings_revision(which) {
  if (typeof Module === 'undefined' || !Module.ccall || typeof Module._piccolo_web_revision !== 'function') {
    return 0;
  }
  return Module.ccall('piccolo_web_revision', 'number', ['number'], [PICCOLO_WEB_DOCUMENT[which]]);
}

function piccolo_settings_available() {
  return piccolo_settings_revision('schema') > 0 && piccolo_settings_revision('values') > 0;
}

// Reads a document again if it changed. True when it did.
function piccolo_settings_read(which) {
  const rev = piccolo_settings_revision(which);
  if (rev === 0 || rev === piccolo_settings[which + '_rev']) {
    return false;
  }
  try {
    piccolo_settings[which] = JSON.parse(Module.ccall('piccolo_web_document', 'string', ['number'], [PICCOLO_WEB_DOCUMENT[which]]));
  } catch (error) {
    console.log('Settings: can\'t read the ' + which + ': ' + error.message);
    return false;
  }
  piccolo_settings[which + '_rev'] = rev;
  return true;
}

function piccolo_settings_send(command, a, key, text) {
  const taken = Module.ccall('piccolo_web_command', 'number', ['number', 'number', 'number', 'string', 'string'],
                             [PICCOLO_WEB_COMMAND[command], a, 0, key, text]);
  if (taken === 0) {
    piccolo_settings_update();   // refused: the row goes back to what piccolo has
  }
}

function piccolo_settings_scope() {
  return PICCOLO_WEB_SCOPE[piccolo_settings.values.scope];
}

function piccolo_settings_scope_label(id) {
  for (const scope of piccolo_settings.values.scopes) {
    if (scope.id === id) {
      return scope.label;
    }
  }
  return '';
}

// Where a row's changes go: SCOPE, or the row it names (a core option's SAVE TO).
function piccolo_settings_row_scope(row) {
  const layer = row.layer !== undefined ? piccolo_settings.values.values[row.layer] : undefined;
  return layer !== undefined ? PICCOLO_WEB_SCOPE[layer.value] : piccolo_settings_scope();
}

function piccolo_settings_set(row, value) {
  piccolo_settings_send('set', piccolo_settings_row_scope(row), row.key, String(value));
}

// --- a row --------------------------------------------------------------------

function piccolo_settings_element(tag, name, text) {
  const element = document.createElement(tag);
  if (name !== '') {
    element.className = name;
  }
  if (text !== undefined) {
    element.textContent = text;
  }
  return element;
}

function piccolo_settings_press(name, text, act) {
  const button = piccolo_settings_element('button', name, text);
  button.type = 'button';
  button.addEventListener('click', act);
  return button;
}

// What piccolo shows for the value: its own text, else the value.
function piccolo_settings_text(value) {
  return value.text !== undefined ? value.text : value.value;
}

// Each control: { element, input (what is greyed out), update(value) }.

function piccolo_settings_list_control(row, options) {
  const select = piccolo_settings_element('select', 'field');
  for (const option of options) {
    const item = piccolo_settings_element('option', '', option.label);
    item.value = option.value;
    item.disabled = option.enabled === false;
    select.appendChild(item);
  }
  select.addEventListener('change', function () {
    if (row.confirm !== undefined && select.value === 'true' && !window.confirm(row.confirm)) {
      select.value = 'false';
      return;
    }
    piccolo_settings_set(row, select.value);
  });
  return {
    element: select, input: select,
    update: function (value) {
      const other = select.querySelector('.other');
      if (other !== null) {
        other.remove();
      }
      select.value = value.value;
      if (select.selectedIndex === -1) {   // a value that isn't offered (an old file, a device unplugged)
        const item = piccolo_settings_element('option', 'other', piccolo_settings_text(value));
        item.value = value.value;
        select.appendChild(item);
        select.value = value.value;
      }
    },
  };
}

function piccolo_settings_slider(row) {
  const box = piccolo_settings_element('div', 'slide');
  const input = document.createElement('input');
  const text = piccolo_settings_element('span', '');
  input.type = 'range';
  input.min = row.min;
  input.max = row.max;
  input.step = row.step > 0 ? row.step : 'any';
  box.appendChild(input);
  box.appendChild(text);
  let dragging = false;
  let timer = 0;
  input.addEventListener('input', function () {
    dragging = true;
    if (timer === 0) {
      timer = setTimeout(function () {
        timer = 0;
        piccolo_settings_set(row, input.value);
      }, PICCOLO_SETTINGS_POLL_MS);
    }
  });
  input.addEventListener('change', function () {
    clearTimeout(timer);
    timer = 0;
    dragging = false;
    piccolo_settings_set(row, input.value);
  });
  return {
    element: box, input: input,
    update: function (value) {
      if (!dragging) {
        input.value = value.value;   // (not under the finger)
      }
      text.textContent = piccolo_settings_text(value);
    },
  };
}

function piccolo_settings_field(row) {
  const input = piccolo_settings_element('input', 'field');
  input.type = 'text';
  input.autocomplete = 'off';
  if (row.type !== 'text') {
    input.inputMode = 'decimal';   // a number without limits
  } else if (row.max_length > 0) {
    input.maxLength = row.max_length;
  }
  input.addEventListener('change', function () { piccolo_settings_set(row, input.value); });
  input.addEventListener('keydown', function (event) {
    if (event.key === 'Enter') {
      input.blur();   // done: that is its change
    }
  });
  return {
    element: input, input: input,
    update: function (value) {
      if (document.activeElement !== input) {
        input.value = value.value;
      }
    },
  };
}

function piccolo_settings_color(row) {
  const input = document.createElement('input');
  input.type = 'color';
  input.addEventListener('change', function () { piccolo_settings_set(row, input.value.toUpperCase()); });
  return { element: input, input: input, update: function (value) { input.value = value.value.toLowerCase(); } };
}

function piccolo_settings_control(row) {
  if (row.type === 'bool') {
    return piccolo_settings_list_control(row, [{ value: 'true', label: piccolo_web_text('web_on') },
                                               { value: 'false', label: piccolo_web_text('web_off') }]);
  }
  if (row.type === 'enum') {
    return piccolo_settings_list_control(row, row.options);
  }
  if ((row.type === 'int' || row.type === 'real') && row.max > row.min) {
    return piccolo_settings_slider(row);
  }
  if (row.type === 'color') {
    return piccolo_settings_color(row);
  }
  return piccolo_settings_field(row);
}

// The text an action asks for first (SAVE THEME's name), or null: not now. A
// name already taken replaces what has it, so that is asked too.
function piccolo_settings_ask(ask) {
  const answer = window.prompt(ask.label, ask.value);
  if (answer === null || answer.trim() === '') {
    return null;
  }
  const text = answer.trim().slice(0, ask.max_length);
  const same = ask.taken.find(function (name) { return name.toUpperCase() === text.toUpperCase(); });
  if (same !== undefined && !window.confirm(same + '\n' + ask.taken_text)) {
    return null;
  }
  return text;
}

// An action: a button, with piccolo's own question first when it has one.
function piccolo_settings_draw_action(row) {
  const item = piccolo_settings_element('li', 'block');
  const button = piccolo_settings_press('field', row.label, function () {
    if (piccolo_quick_open_page(row.key)) {
      return;   // a page of the QUICK MENU's, not an action
    }
    if (row.confirm !== undefined && !window.confirm(row.confirm)) {
      return;
    }
    const text = row.ask !== undefined ? piccolo_settings_ask(row.ask) : (row.text !== undefined ? row.text : '');
    if (text === null) {
      return;
    }
    piccolo_settings_send('run', row.a !== undefined ? row.a : 0, row.key, text);
    if (row.native === true) {   // it opens in the picture
      piccolo_files_set_open(false);
      document.getElementById('canvas').focus();
    }
    if (row.canvas === true) {
      document.getElementById('canvas').focus();   // the next key is piccolo's, not the sidebar's
    }
  });
  button.title = row.help !== undefined ? row.help : '';
  item.appendChild(button);
  piccolo_settings.rows.push({ row: row, update: function (value) { button.disabled = value.enabled === false; } });
  return item;
}

// The small buttons of a row (a guest's KICK and BAN), as piccolo gives them.
function piccolo_settings_draw_buttons(buttons) {
  const side = piccolo_settings_element('div', 'full buttons');
  for (const act of buttons) {
    const button = piccolo_settings_press('small', act.label, function () {
      if (act.confirm !== undefined && !window.confirm(act.confirm)) {
        return;
      }
      piccolo_settings_send('run', act.a, act.key, act.text);
      if (act.canvas === true) {
        document.getElementById('canvas').focus();   // the next key is piccolo's, not the sidebar's
      }
    });
    button.title = act.help;
    button.disabled = act.enabled === false;
    side.appendChild(button);
  }
  return side;
}

// A folder of piccolo's: a press chooses another one, in the sidebar too.
function piccolo_settings_draw_folder(row) {
  const choose = function () {
    piccolo_settings.folder = { row: row, at: '' };
    document.querySelector('#sidebar .ms-list').scrollTop = 0;
    piccolo_settings_draw();
  };
  if (row.adds === true) {
    const add = piccolo_settings_element('li', 'block');
    const button = piccolo_settings_press('field', row.label, choose);
    button.title = row.help;
    add.appendChild(button);
    return add;
  }
  const item = piccolo_settings_element('li', 'setting');
  item.appendChild(piccolo_settings_element('label', '', row.label));
  const side = document.createElement('div');
  const button = piccolo_settings_press('field path', '', choose);
  button.title = row.help;
  side.appendChild(button);
  const reset = piccolo_settings_press('small', piccolo_web_text('reset'), function () { piccolo_settings_send('reset', 0, row.key, ''); });
  reset.title = piccolo_web_text('reset_help_global');
  side.appendChild(reset);
  item.appendChild(side);
  if (Array.isArray(row.buttons)) {
    item.appendChild(piccolo_settings_draw_buttons(row.buttons));
  }
  piccolo_settings.rows.push({
    row: row,
    update: function (value) {
      button.textContent = piccolo_settings_text(value);
      reset.hidden = value.can_reset !== true;
    },
  });
  return item;
}

// A line that is only read (this device's ID, the beacon's status).
function piccolo_settings_draw_info(row) {
  const item = piccolo_settings_element('li', 'setting');
  const text = piccolo_settings_element('span', 'info');
  item.appendChild(piccolo_settings_element('label', '', row.label));
  item.appendChild(text);
  item.title = row.help !== undefined ? row.help : '';
  const note = piccolo_settings_element('div', 'hint full');
  item.appendChild(note);
  if (Array.isArray(row.buttons)) {
    item.appendChild(piccolo_settings_draw_buttons(row.buttons));
  }
  piccolo_settings.rows.push({
    row: row,
    update: function (value) {
      text.textContent = piccolo_settings_text(value);
      note.textContent = value.note !== undefined ? value.note : '';
    },
  });
  return item;
}

// A code of rows of 0 and 1, "/" between them, with the white around it scanners want.
function piccolo_settings_qr(text) {
  const rows = text.split('/');
  const size = rows.length + 8;
  let path = '';
  rows.forEach(function (row, y) {
    for (let x = 0; x < row.length; x++) {
      path += row[x] === '1' ? 'M' + (x + 4) + ' ' + (y + 4) + 'h1v1h-1z' : '';
    }
  });
  return '<svg viewBox="0 0 ' + size + ' ' + size + '" shape-rendering="crispEdges"><path fill="#fff" d="M0 0h' + size + 'v' + size + 'h-' + size +
         'z"/><path fill="#000" d="' + path + '"/></svg>';
}

// A text to copy (a guest link): the press copies it, and a phone can scan its QR.
function piccolo_settings_draw_copy(row) {
  const item = piccolo_settings_element('li', 'block');
  const code = piccolo_settings_element('div', 'qr');
  let text = '';
  let drawn = '';
  const button = piccolo_settings_press('field', row.label, function () {
    const copied = navigator.clipboard !== undefined ? navigator.clipboard.writeText(text) : Promise.reject(new Error('no clipboard'));
    copied.then(function () {
      button.textContent = row.copied;
      setTimeout(function () { button.textContent = row.label; }, 2000);
    }).catch(function () { window.prompt(row.label, text); });   // to copy by hand
  });
  button.title = row.help;
  item.appendChild(button);
  item.appendChild(code);
  piccolo_settings.rows.push({
    row: row,
    update: function (value) {
      text = value.value;
      if (drawn !== value.qr) {
        drawn = value.qr;
        code.innerHTML = /^[01/]+$/.test(value.qr) ? piccolo_settings_qr(value.qr) : '';
      }
    },
  });
  return item;
}

// The override squares in the theme's colors (core.html), as the native rows',
// one for each layer there is now, filled when it holds a value
// (a press takes it off there); RESET is for the scope being edited.
function piccolo_settings_draw_marks(row, marks, value) {
  marks.textContent = '';
  if (row.overridable === true) {
    for (const scope of piccolo_settings.values.scopes) {
      if (scope.id === 'global') {
        continue;   // it has no square
      }
      const set = value.set_in !== undefined && value.set_in.includes(scope.id);
      const mark = piccolo_settings_press('mark mark-' + scope.id + (set ? ' set' : ''), '', function () {
        piccolo_settings_send('reset', PICCOLO_WEB_SCOPE[scope.id], row.key, '');
      });
      mark.title = set ? scope.label + '. ' + piccolo_web_text('reset_help_override') : scope.label;
      mark.setAttribute('aria-label', mark.title);
      mark.disabled = !set;
      marks.appendChild(mark);
    }
  }
  marks.hidden = marks.children.length === 0;
}

function piccolo_settings_draw_row(row) {
  if (row.type === 'action') {
    return piccolo_settings_draw_action(row);
  }
  if (row.type === 'copy') {
    return piccolo_settings_draw_copy(row);
  }
  if (row.type === 'folder') {
    return piccolo_settings_draw_folder(row);
  }
  if (row.type === 'info') {
    return piccolo_settings_draw_info(row);
  }
  const item = piccolo_settings_element('li', 'setting');
  const side = document.createElement('div');
  const label = piccolo_settings_element('label', '', row.label);
  const marks = piccolo_settings_element('div', 'marks');
  side.appendChild(label);
  side.appendChild(marks);
  item.appendChild(side);
  const control = piccolo_settings_control(row);
  control.input.id = 'setting-' + row.key;
  label.htmlFor = control.input.id;
  if (row.help !== undefined) {
    label.title = row.help;
    control.input.title = row.help;
  }
  const value_side = document.createElement('div');
  value_side.appendChild(control.element);
  const reset = piccolo_settings_press('small', piccolo_web_text('reset'), function () {
    piccolo_settings_send('reset', piccolo_settings_row_scope(row), row.key, '');
  });
  value_side.appendChild(reset);
  item.appendChild(value_side);
  const note = piccolo_settings_element('div', 'hint full');
  item.appendChild(note);
  let drawn = '';
  piccolo_settings.rows.push({
    row: row,
    update: function (value) {
      control.update(value);
      control.input.disabled = value.enabled === false;
      reset.hidden = value.can_reset !== true;
      reset.title = piccolo_web_text(piccolo_settings_row_scope(row) === PICCOLO_WEB_SCOPE.global ? 'reset_help_global' : 'reset_help_override');
      note.textContent = value.note !== undefined ? value.note : '';
      const signature = JSON.stringify([piccolo_settings.values.scopes, value.set_in]);
      if (signature !== drawn) {
        drawn = signature;
        piccolo_settings_draw_marks(row, marks, value);
      }
    },
  });
  return item;
}

// --- the pages ------------------------------------------------------------------

function piccolo_settings_draw_head(text) {
  const head = piccolo_settings_element('li', 'head');
  head.appendChild(piccolo_settings_element('span', 'name', text));
  return head;
}

// The pages whose way in is here: the list ('') or another page.
function piccolo_settings_draw_list(list, parent) {
  for (const page of piccolo_settings.schema.pages) {
    if (page.tab === true || (page.parent !== undefined ? page.parent : '') !== parent) {
      continue;
    }
    const item = piccolo_settings_element('li', 'page');
    const button = piccolo_settings_press('', '', function () { piccolo_settings_go(page.id); });
    button.appendChild(piccolo_settings_element('span', 'name', page.label));
    button.appendChild(piccolo_settings_element('span', '', '\u203a'));
    item.appendChild(button);
    list.appendChild(item);
  }
}

// Where the changes go: piccolo's one SCOPE, the native windows' too. A page
// where nothing can be overridden keeps it, greyed at GLOBAL.
// `global`: the QUICK MENU doesn't offer GLOBAL, as piccolo's own.
function piccolo_settings_draw_scope(list, overridable, global) {
  const head = piccolo_settings_draw_head(piccolo_web_text('scope'));
  head.title = piccolo_web_text('scope_help');
  list.appendChild(head);
  const item = piccolo_settings_element('li', 'wrap');
  const row = piccolo_settings_element('div', 'pair');
  item.appendChild(row);
  list.appendChild(item);
  let drawn = '';
  piccolo_settings.scope_rows.push(function () {
    const shown = overridable ? piccolo_settings.values.scope : 'global';
    const signature = JSON.stringify([piccolo_settings.values.scopes, shown]);
    if (signature === drawn) {
      return;
    }
    drawn = signature;
    row.textContent = '';
    for (const scope of piccolo_settings.values.scopes) {
      if (scope.id === 'global' && !global) {
        continue;
      }
      const button = piccolo_settings_press(scope.id === shown ? 'small go' : 'small', scope.label, function () {
        piccolo_settings_send('set_scope', PICCOLO_WEB_SCOPE[scope.id], '', '');
      });
      button.setAttribute('aria-pressed', scope.id === shown ? 'true' : 'false');
      button.disabled = !overridable;
      row.appendChild(button);
    }
  });
}

function piccolo_settings_draw_note(list, note) {
  if (note !== undefined) {
    const item = piccolo_settings_element('li', 'block');
    item.appendChild(piccolo_settings_element('div', 'hint', note));
    list.appendChild(item);
  }
}

function piccolo_settings_draw_page(list, page) {
  let overridable = false;
  for (const section of page.sections) {
    for (const row of section.rows) {
      overridable = overridable || row.overridable === true;
    }
  }
  const quick = page.form === true;   // the QUICK MENU's (piccolo-quick.js)
  const plain = quick && page.reset === undefined;   // no settings in it: no SCOPE, no RESET ALL
  if (!plain) {
    piccolo_settings_draw_scope(list, overridable, !quick);
  }
  piccolo_settings_draw_note(list, page.note);
  for (const section of page.sections) {
    if (section.rows.length === 0 && section.note === undefined) {
      continue;
    }
    if (section.label !== '' || !plain) {
      list.appendChild(piccolo_settings_draw_head(section.label !== '' ? section.label : page.label));
    }
    piccolo_settings_draw_note(list, section.note);
    for (const row of section.rows) {
      list.appendChild(piccolo_settings_draw_row(row));
    }
  }
  if (!quick || page.parent !== undefined) {
    piccolo_settings_draw_list(list, page.id);
  }
  if (plain) {
    return;
  }
  const all = piccolo_settings_element('li', 'block');
  all.appendChild(piccolo_settings_press('field', piccolo_web_text('reset_all'), function () {
    const scope = overridable ? piccolo_settings.values.scope : 'global';   // (as its SCOPE row shows)
    const question = { page: page.label, scope: piccolo_settings_scope_label(scope) };
    if (window.confirm(piccolo_web_text('web_settings_reset_all_question', question))) {
      piccolo_settings_send('reset_page', piccolo_settings_scope(), quick ? page.reset : page.id, '');
    }
  }));
  list.appendChild(all);
}

// The page open, or null: the list (also when the page is gone from the schema).
function piccolo_settings_open_page() {
  for (const page of piccolo_settings.schema.pages) {
    if (page.id === piccolo_settings.page) {
      return page;
    }
  }
  piccolo_settings.page = '';
  return null;
}

// RECENT, the tab (undefined: an older piccolo.wasm hasn't got it).
function piccolo_settings_tab_page() {
  return piccolo_settings.schema.pages.find(function (page) { return page.id === piccolo_settings.tab && page.tab === true; });
}

// CHOOSE FOLDER: what is in piccolo's folder, the only one the browser keeps.
function piccolo_settings_draw_chooser(list) {
  const chosen = piccolo_settings.folder;
  const root = multitap_storage.folder;
  const value = piccolo_settings.values.values[chosen.row.key];
  let at = chosen.at !== '' ? chosen.at : (value !== undefined ? value.value : root);
  let entries = [];
  try {
    at = at === root || at.startsWith(root + '/') ? at : root;
    entries = piccolo_files_list(at);
  } catch (error) {
    at = root;   // it isn't there any more
    entries = piccolo_files_list(root);
  }
  const go = function (folder) {
    chosen.at = folder;
    list.scrollTop = 0;
    piccolo_settings_draw();
  };
  list.appendChild(piccolo_settings_draw_head(chosen.row.label));
  const use = piccolo_settings_element('li', 'block');
  use.appendChild(piccolo_settings_element('div', 'hint', at));
  use.appendChild(piccolo_settings_press('field', piccolo_web_text('picker_use_folder'), function () {
    piccolo_settings.folder = null;
    piccolo_settings_send('set', 0, chosen.row.key, at);
    piccolo_settings_draw();
  }));
  list.appendChild(use);
  const folder_item = function (name, folder) {
    const item = piccolo_settings_element('li', 'folder');
    item.appendChild(piccolo_settings_element('span', 'name', name));
    item.addEventListener('click', function () { go(folder); });
    list.appendChild(item);
  };
  if (at !== root) {
    folder_item('..', piccolo_files_parent(at));
  }
  for (const entry of entries) {
    if (entry.folder) {
      folder_item(entry.name + '/', piccolo_files_join(at, entry.name));
    }
  }
}

// A question of piccolo's, alone in the sidebar until it is answered.
function piccolo_settings_draw_question() {
  const question = piccolo_settings.question;
  multitap_sidebar_show({ title: question.title, back: false, action: null, html: null, footer: '' });
  const list = document.querySelector('#sidebar .ms-list');
  list.textContent = '';
  const item = piccolo_settings_element('li', 'block');
  for (const text of question.text) {
    if (text !== '') {
      item.appendChild(piccolo_settings_element('div', 'hint', text));
    }
  }
  const input = piccolo_settings_element('input', 'field');
  const answer = function (button) {
    piccolo_settings_send('run', button, 'question:' + question.id, question.input ? input.value : '');
  };
  if (question.input) {
    input.type = 'text';
    input.autocomplete = 'off';
    input.value = question.initial;
    input.inputMode = question.digits ? 'numeric' : 'text';
    if (question.max_length > 0) {
      input.maxLength = question.max_length;
    }
    input.addEventListener('input', function () {
      input.value = question.digits ? input.value.replace(/[^0-9]/g, '') : input.value;
    });
    input.addEventListener('keydown', function (event) {
      if (event.key === 'Enter') {
        answer(0);
      }
    });
    item.appendChild(input);
  }
  list.appendChild(item);
  piccolo_settings.answers = question.buttons.map(function (label, i) {
    const block = piccolo_settings_element('li', 'block');
    const button = piccolo_settings_press('field', label, function () { answer(i); });
    block.appendChild(button);
    list.appendChild(block);
    return button;
  });
  if (question.input) {
    input.focus();
  }
}

// Every poll, after the live document: the question there is now. The sidebar
// opens for it and goes back to how it was.
function piccolo_settings_ask_refresh() {
  const live = piccolo_quick.live;
  const now = live !== null && live.question !== undefined ? live.question : null;
  const was = piccolo_settings.question;
  if (now === null && was === null) {
    return;
  }
  piccolo_settings.question = now;
  if (now === null) {
    multitap_sidebar_set_open(piccolo_settings.asked_open);
    piccolo_files_refresh(true);
    piccolo_settings_refresh(true);
    piccolo_quick.form = '';
    document.getElementById('canvas').focus();
    return;
  }
  if (was === null) {
    piccolo_settings.asked_open = multitap_sidebar.open;
  }
  if (was === null || was.id !== now.id) {
    multitap_sidebar_set_open(true);
    piccolo_settings_draw_question();
    return;
  }
  for (let i = 0; i < piccolo_settings.answers.length; i++) {   // (its time left counts down)
    piccolo_settings.answers[i].textContent = now.buttons[i];
  }
}

// The sidebar is closed with a question up: its own answer to that.
function piccolo_settings_ask_close() {
  const question = piccolo_settings.question;
  if (question === null) {
    return false;
  }
  piccolo_settings_send('run', question.closed, 'question:' + question.id, '');
  return true;
}

// A page piccolo wants seen: a window's, or PAIR because a device asks.
function piccolo_settings_go_refresh() {
  const live = piccolo_quick.live;
  if (live === null || live.go === undefined || live.go === piccolo_settings.went) {
    return;
  }
  piccolo_settings.went = live.go;
  if (live.go === 0) {
    return;
  }
  piccolo_settings_read('schema');
  piccolo_quick.settings = piccolo_quick_is_open();   // over the QUICK MENU: back goes to it
  piccolo_settings_open('settings');
  piccolo_settings_go(live.go_page);
}

// piccolo knows which page is up, also when none is any more.
function piccolo_settings_tell() {
  const page = multitap_sidebar.open && piccolo_settings.tab === 'settings' ? piccolo_settings.page : '';
  if (page !== piccolo_settings.told && piccolo_settings_available()) {
    piccolo_settings.told = page;
    piccolo_settings_send('run', 0, 'page', page);
  }
}

function piccolo_settings_draw() {
  const tab = piccolo_settings.tab === 'settings' ? undefined : piccolo_settings_tab_page();
  const page = tab !== undefined ? tab : piccolo_settings_open_page();
  const choosing = piccolo_settings.folder !== null && page !== null;
  if (choosing) {
    multitap_sidebar_show({ title: piccolo_web_text('picker_folder_title'), back: true, action: null, html: null, footer: '' });
  } else if (tab !== undefined) {
    piccolo_settings_show_tab(tab.id, '');
  } else if (page === null) {
    piccolo_settings_show_tab('settings', piccolo_web_text('web_settings_kept'));
  } else {
    multitap_sidebar_show({ title: page.label, back: true, action: null, html: null, footer: piccolo_web_text('web_settings_kept') });
  }
  const list = document.querySelector('#sidebar .ms-list');
  const scroll = list.scrollTop;
  list.textContent = '';
  piccolo_settings.rows = [];
  piccolo_settings.scope_rows = [];
  if (choosing) {
    piccolo_settings_draw_chooser(list);
  } else if (page === null) {
    piccolo_settings_draw_list(list, '');
  } else {
    piccolo_settings_draw_page(list, page);
    piccolo_settings_update();
  }
  list.scrollTop = scroll;
}

// The values in the rows there are: nothing is made again, so a field being
// typed in and an open list stay as they are.
function piccolo_settings_update() {
  for (const update of piccolo_settings.scope_rows) {
    update();
  }
  for (const item of piccolo_settings.rows) {
    const value = piccolo_settings.values.values[item.row.key];
    if (value !== undefined) {
      item.update(value);
    }
  }
}

// --- the sidebar ------------------------------------------------------------------

// The sidebar's first level: OPEN GAME and the tabs.
function piccolo_settings_show_tab(tab, footer) {
  const tabs = piccolo_settings_available() ? [{ id: 'files', label: piccolo_web_text('web_files') },
                                               { id: 'recent', label: piccolo_web_text('continue_recent') },
                                               { id: 'settings', label: piccolo_web_text('web_settings') }] : [];
  multitap_sidebar_show({ title: 'piccolo', back: piccolo_quick.settings, action: { label: piccolo_web_text('web_open_game'), act: 'open' },
                          tabs: tabs, tab: tab, html: null, footer: footer });
}

// What changed in piccolo since the last time (or all of it, `always`).
function piccolo_settings_refresh(always) {
  if (piccolo_settings.question !== null) {
    return;
  }
  if (!multitap_sidebar.open || (piccolo_settings.tab !== 'settings' && piccolo_settings.tab !== 'recent') || !piccolo_settings_available()) {
    return;
  }
  piccolo_settings_read('schema');
  piccolo_settings_read('values');
  if (piccolo_settings.schema === null || piccolo_settings.values === null) {
    return;
  }
  const schema = piccolo_settings.schema_rev !== piccolo_settings.drawn_schema;
  const values = piccolo_settings.values_rev !== piccolo_settings.drawn_values;
  piccolo_settings.drawn_schema = piccolo_settings.schema_rev;
  piccolo_settings.drawn_values = piccolo_settings.values_rev;
  if (schema || always) {
    piccolo_settings_draw();
  } else if (values) {
    piccolo_settings_update();
  }
}

function piccolo_settings_go(page) {
  piccolo_settings.page = page;
  piccolo_settings.folder = null;
  document.querySelector('#sidebar .ms-list').scrollTop = 0;
  piccolo_settings_refresh(true);
}

function piccolo_settings_back() {
  if (piccolo_settings.folder !== null) {
    piccolo_settings_go(piccolo_settings.page);   // out of CHOOSE FOLDER
    return;
  }
  if ((piccolo_settings.page === '' || piccolo_settings.tab === 'quick') && piccolo_quick_back()) {
    return;   // the quick menu's, or opened from it
  }
  const page = piccolo_settings.schema !== null ? piccolo_settings_open_page() : null;
  piccolo_settings_go(page !== null && page.parent !== undefined ? page.parent : '');
}

function piccolo_settings_open(tab) {
  piccolo_settings.tab = tab;
  piccolo_settings.page = '';
  piccolo_settings.folder = null;
  piccolo_files_set_open(true);
}

// From Module.onRuntimeInitialized, before FILES's start.
function piccolo_settings_start() {
  const sidebar = document.getElementById('sidebar');
  sidebar.querySelector('.ms-tabs').addEventListener('click', function (event) {
    if (event.target.dataset.tab !== undefined && piccolo_settings.tab !== 'quick') {
      piccolo_settings_open(event.target.dataset.tab);
    }
  });
  // The keys pressed in the sidebar are its own: SDL listens on the window.
  for (const type of ['keydown', 'keyup', 'keypress']) {
    sidebar.addEventListener(type, function (event) { event.stopPropagation(); });
  }
  window.addEventListener('piccolo-language-change', function () { piccolo_settings_refresh(true); });
  let offered = false;
  setInterval(function () {
    if (!offered && piccolo_settings_available()) {
      offered = true;   // piccolo has its settings ready: SETTINGS joins FILES
      piccolo_files_show();
    }
    piccolo_settings_tell();
    piccolo_settings_refresh(false);
    piccolo_quick_refresh();
    piccolo_settings_ask_refresh();
    piccolo_settings_go_refresh();
    piccolo_hud_refresh();
  }, PICCOLO_SETTINGS_POLL_MS);
}
