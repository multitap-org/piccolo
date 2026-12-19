// piccolo's HUD in the page: STATISTICS as the card of frontends-common's
// multitap-hud.js, in place of the chip piccolo draws elsewhere. Its square's
// bars say how well the game keeps its speed. piccolo has the numbers (its
// "live" document's "hud").

'use strict';

const PICCOLO_HUD_LEVEL_KEY = 'piccolo-hud-level';   // STATISTICS as it was when the square hid the card

// The square is STATISTICS' switch: OFF, or what it last was.
function piccolo_hud_toggle() {
  const live = piccolo_quick.live;
  if (live === null || live.hud === undefined) {
    return;
  }
  let level = 'off';
  try {
    if (live.hud.level !== 'off') {
      localStorage.setItem(PICCOLO_HUD_LEVEL_KEY, live.hud.level);
    } else {
      level = localStorage.getItem(PICCOLO_HUD_LEVEL_KEY) || 'detailed';
    }
  } catch (error) {
    level = live.hud.level === 'off' ? 'detailed' : 'off';
  }
  piccolo_settings_send('set', 0, 'statistics', level);
}

// Every poll, after the live document.
function piccolo_hud_refresh() {
  const live = piccolo_quick.live;
  if (live === null || live.running !== true || live.hud === undefined || !document.body.classList.contains('playing')) {
    multitap_hud_show({ bars: null, shown: false, html: '' });
    return;
  }
  document.getElementById('hud-open').title = live.hud.name;
  let html = '<span class="who">' + multitap_sidebar_escape(live.hud.title) + '</span>';
  for (const line of live.hud.lines) {
    html += '<span class="ln pair"><span>' + multitap_sidebar_escape(line.label) + '</span>' + multitap_sidebar_escape(line.text) + '</span>';
  }
  multitap_hud_show({ bars: live.hud.bars, shown: live.hud.level !== 'off', html: html });
}
