// FILES in piccolo's sidebar (docs/wasm.md; the sidebar is frontends-common's
// multitap-sidebar.js): the session's filesystem, what piccolo sees, starting in its folder (saves, states, settings, games).
// Download, upload, delete, and open a file in piccolo. Changes inside
// piccolo's folder reach OPFS with the next storage sync (multitap-storage.js, from frontends-common).

'use strict';

const piccolo_files = {
  folder: '',          // the folder shown
  signature: '',       // what was drawn last (redrawn only when it changes)
  timer: 0,
  footer: '',          // the line under the list: where the files are, and the space they use
};

const PICCOLO_FILES_OPEN_KEY = 'piccolo-files-open';

// Open beside the picture as it was left; over it (a phone, or the touch pad
// is shown) it never starts open.
function piccolo_files_remembered_open() {
  if (multitap_sidebar_is_over()) {
    return false;
  }
  try {
    return localStorage.getItem(PICCOLO_FILES_OPEN_KEY) === '1';
  } catch (error) {
    return false;
  }
}

// Over the picture, a game that opens closes it.
function piccolo_files_out_of_the_way() {
  if (multitap_sidebar_is_over()) {
    piccolo_files_set_open(false);
  }
}

function piccolo_files_element(id) {
  return document.getElementById(id);
}

function piccolo_files_size(bytes) {
  if (bytes < 1024) {
    return bytes + ' B';
  }
  if (bytes < 1024 * 1024) {
    return (bytes / 1024).toFixed(1) + ' KB';
  }
  return (bytes / (1024 * 1024)).toFixed(1) + ' MB';
}

function piccolo_files_join(folder, name) {
  return folder === '/' ? '/' + name : folder + '/' + name;
}

function piccolo_files_parent(folder) {
  const slash = folder.lastIndexOf('/');
  return slash <= 0 ? '/' : folder.substring(0, slash);
}

// The folder's entries: folders first, then files, each by name.
function piccolo_files_list(folder) {
  const entries = [];
  for (const name of Module.FS.readdir(folder)) {
    if (name === '.' || name === '..') {
      continue;
    }
    try {
      const stat = Module.FS.stat(piccolo_files_join(folder, name));
      entries.push({ name: name, folder: multitap_storage_is_folder(stat.mode), size: stat.size, mtime: Number(stat.mtime) });
    } catch (error) {
      // Gone since readdir.
    }
  }
  entries.sort(function (a, b) {
    if (a.folder !== b.folder) {
      return a.folder ? -1 : 1;
    }
    return a.name.localeCompare(b.name);
  });
  return entries;
}

function piccolo_files_button(text, title, action) {
  const button = document.createElement('button');
  button.className = 'small';
  button.type = 'button';
  button.textContent = text;
  button.title = title;
  button.addEventListener('click', function (event) {
    event.stopPropagation();
    action();
  });
  return button;
}

function piccolo_files_download(path) {
  // A copy: a Blob can't hold a view of the module's shared memory.
  const data = new Uint8Array(Module.FS.readFile(path));
  const url = URL.createObjectURL(new Blob([data]));
  const link = document.createElement('a');
  link.href = url;
  link.download = path.substring(path.lastIndexOf('/') + 1);
  document.body.appendChild(link);
  link.click();
  link.remove();
  setTimeout(function () { URL.revokeObjectURL(url); }, 10000);
}

function piccolo_files_remove_tree(path) {
  if (multitap_storage_is_folder(Module.FS.stat(path).mode)) {
    for (const name of Module.FS.readdir(path)) {
      if (name !== '.' && name !== '..') {
        piccolo_files_remove_tree(path + '/' + name);
      }
    }
    Module.FS.rmdir(path);
  } else {
    Module.FS.unlink(path);
  }
}

function piccolo_files_delete(path, folder) {
  const name = path.substring(path.lastIndexOf('/') + 1);
  const question = folder ? 'web_files_delete_tree_question' : 'web_files_delete_question';
  if (!window.confirm(piccolo_web_text(question, { name }))) {
    return;
  }
  try {
    piccolo_files_remove_tree(path);
  } catch (error) {
    window.alert(piccolo_web_text('web_files_delete_error', { error: error.message }));
  }
  multitap_storage_sync();
  piccolo_files_refresh(true);
}

function piccolo_files_open_in_piccolo(path) {
  piccolo_files_out_of_the_way();
  Module.ccall('multitap_web_open', null, ['string'], [path]);
  piccolo_files_element('canvas').focus();
}

// Whether `bytes` more fit in what this browser gives the page (true when it
// doesn't say).
async function piccolo_files_fits(bytes) {
  if (multitap_storage.root === null || !navigator.storage || !navigator.storage.estimate) {
    return true;
  }
  try {
    const estimate = await navigator.storage.estimate();
    return !estimate.quota || (estimate.usage || 0) + bytes <= estimate.quota;
  } catch (error) {
    return true;
  }
}

// Games go in piccolo's games folder: made at the start, so uploads have a
// place other than piccolo's own folder (its saves, states and settings).
function piccolo_files_games_folder() {
  return piccolo_files_join(multitap_storage.folder, 'games');
}

function piccolo_files_make_games_folder() {
  try {
    Module.FS.mkdir(piccolo_files_games_folder());
  } catch (error) {
    // Already there.
  }
}

// An upload into piccolo's own folder goes to its games folder (Andrés,
// 2026-12-29), and FILES shows it there.
async function piccolo_files_upload(files) {
  let folder = piccolo_files.folder;
  if (folder === multitap_storage.folder) {
    piccolo_files_make_games_folder();
    folder = piccolo_files_games_folder();
    piccolo_files.folder = folder;
  }
  for (const file of files) {
    if (!(await piccolo_files_fits(file.size))) {
      window.alert(piccolo_web_text('web_files_no_room', { name: file.name }));
      continue;
    }
    const name = file.name.replace(/[\/\\]/g, '_');
    const path = piccolo_files_join(folder, name);
    try {
      const data = new Uint8Array(await file.arrayBuffer());
      if (Module.FS.readdir(folder).includes(name)) {
        if (multitap_storage_is_folder(Module.FS.stat(path).mode)) {
          throw new Error(piccolo_web_text('web_files_folder_conflict'));
        }
        if (!window.confirm(piccolo_web_text('web_files_overwrite', { path }))) {
          continue;
        }
      }
      Module.FS.writeFile(path, data);
    } catch (error) {
      window.alert(piccolo_web_text('web_files_write_error', { name, error: error.message }));
    }
  }
  multitap_storage_sync();
  piccolo_files_refresh(true);
}

function piccolo_files_go(folder) {
  piccolo_files.folder = folder;
  piccolo_files_refresh(true);
}

function piccolo_files_draw_path(path) {
  const parts = piccolo_files.folder.split('/').filter(function (part) { return part !== ''; });
  let target = '';
  const root = piccolo_files_button('/', piccolo_web_text('web_files_root'), function () { piccolo_files_go('/'); });
  path.appendChild(root);
  for (const part of parts) {
    target += '/' + part;
    const where = target;
    path.appendChild(piccolo_files_button(part + '/', where, function () { piccolo_files_go(where); }));
  }
}

// The list: FILES with its buttons, the folder, then what is in it.
function piccolo_files_draw(entries) {
  const list = document.querySelector('#sidebar .ms-list');
  const scroll = list.scrollTop;
  list.textContent = '';
  const head = document.createElement('li');
  head.className = 'head';
  const title = document.createElement('span');
  title.className = 'name';
  title.textContent = piccolo_web_text('web_files');
  head.appendChild(title);
  for (const [text, hint, action] of [
    ['web_home', 'web_home_title', function () { piccolo_files_go(multitap_storage.folder); }],
    ['web_files_add', 'web_files_add_title', function () { piccolo_files_element('files-input').click(); }],
    ['web_files_reload', 'web_files_reload_title', function () { piccolo_files_refresh(true); }]]) {
    head.appendChild(piccolo_files_button(piccolo_web_text(text), piccolo_web_text(hint), action));
  }
  list.appendChild(head);
  const path = document.createElement('li');
  path.id = 'files-path';
  piccolo_files_draw_path(path);
  list.appendChild(path);
  if (piccolo_files.folder !== '/') {
    const up = document.createElement('li');
    up.className = 'folder';
    up.innerHTML = '<span class="name">..</span>';
    up.addEventListener('click', function () { piccolo_files_go(piccolo_files_parent(piccolo_files.folder)); });
    list.appendChild(up);
  }
  for (const entry of entries) {
    const path = piccolo_files_join(piccolo_files.folder, entry.name);
    const row = document.createElement('li');
    row.className = entry.folder ? 'folder' : 'file';
    const name = document.createElement('span');
    name.className = 'name';
    name.textContent = entry.folder ? entry.name + '/' : entry.name;
    name.title = path;
    row.appendChild(name);
    const size = document.createElement('span');
    size.className = 'size';
    size.textContent = entry.folder ? '' : piccolo_files_size(entry.size);
    row.appendChild(size);
    if (entry.folder) {
      row.addEventListener('click', function () { piccolo_files_go(path); });
    } else {
      row.appendChild(piccolo_files_button(piccolo_web_text('web_play'), piccolo_web_text('web_files_open_title'),
                                              function () { piccolo_files_open_in_piccolo(path); }));
      row.appendChild(piccolo_files_button(piccolo_web_text('web_files_download_short'), piccolo_web_text('web_files_download'),
                                              function () { piccolo_files_download(path); }));
      row.addEventListener('dblclick', function () { piccolo_files_open_in_piccolo(path); });
    }
    row.appendChild(piccolo_files_button(piccolo_web_text('web_files_delete_short'), piccolo_web_text('web_files_delete'),
                                            function () { piccolo_files_delete(path, entry.folder); }));
    list.appendChild(row);
  }
  if (entries.length === 0) {
    const empty = document.createElement('li');
    empty.className = 'size';
    empty.textContent = piccolo_web_text('web_files_empty');
    list.appendChild(empty);
  }
  list.scrollTop = scroll;
}

function piccolo_files_show() {
  if (!piccolo_files_shown()) {
    return;   // (the space used comes later: another tab may be there by then)
  }
  piccolo_settings_show_tab('files', piccolo_files.footer);
}

// The sidebar is open on FILES (its other tab is SETTINGS, piccolo-settings.js).
function piccolo_files_shown() {
  return multitap_sidebar.open && piccolo_settings.tab === 'files' && piccolo_settings.question === null;
}

async function piccolo_files_draw_usage() {
  if (multitap_storage.root === null) {
    piccolo_files.footer = piccolo_web_text('web_files_not_kept');
    piccolo_files_show();
    return;
  }
  let size;
  if (navigator.storage && navigator.storage.estimate) {
    try {
      const estimate = await navigator.storage.estimate();
      size = piccolo_files_size(estimate.usage || 0);
    } catch (error) {
      // No estimate: the line without it.
    }
  }
  const storage = piccolo_web_text('web_files_kept');
  piccolo_files.footer = size ? storage + '\n' + piccolo_web_text('web_files_used', { size }) : storage;
  piccolo_files_show();
}

// Redraws when what's in the folder changed (or always, after an action).
function piccolo_files_refresh(always) {
  if (!piccolo_files_shown()) {
    return;
  }
  let entries;
  try {
    entries = piccolo_files_list(piccolo_files.folder);
  } catch (error) {
    // The folder is gone: back to piccolo's.
    piccolo_files.folder = multitap_storage.folder;
    entries = piccolo_files_list(piccolo_files.folder);
  }
  const signature = piccolo_files.folder + '|' + JSON.stringify(entries);
  if (!always && signature === piccolo_files.signature) {
    return;
  }
  piccolo_files.signature = signature;
  piccolo_files_show();
  piccolo_files_draw(entries);
  piccolo_files_draw_usage();
}

function piccolo_files_set_open(open) {
  multitap_sidebar_set_open(open);
  if (!multitap_sidebar_is_over()) {
    try {
      localStorage.setItem(PICCOLO_FILES_OPEN_KEY, open ? '1' : '0');
    } catch (error) {
      // Not remembered: fine.
    }
  }
  if (open) {
    piccolo_files_refresh(true);
    piccolo_settings_refresh(true);
  }
}

// From Module.onRuntimeInitialized (the filesystem exists).
function piccolo_files_start() {
  piccolo_files.folder = multitap_storage.folder;
  piccolo_files_make_games_folder();
  piccolo_files_element('ms-open').hidden = false;
  const input = piccolo_files_element('files-input');
  input.addEventListener('change', function () {
    if (input.files.length > 0) {
      piccolo_files_upload(Array.from(input.files));
    }
    input.value = '';
  });
  if (piccolo_files_remembered_open()) {
    piccolo_files_set_open(true);
  }
  window.addEventListener('piccolo-language-change', function () { piccolo_files_refresh(true); });
  // piccolo writes files as it plays (saves, states): keep the list current.
  piccolo_files.timer = setInterval(function () { piccolo_files_refresh(false); }, 2000);
}
