// The plug-in's keys: what each asks Capture to do, and how its key shows Capture's state.
'use strict';

const PREFIX = 'com.northray.capture.';

// do: the hotkey action key (core/hotkeys.cpp). target: which list the key chooses from in its settings.
// on(state, settings): whether the key shows its second state (live, recording, muted...). Absent: one state only.
const ACTIONS = {
  scene: { do: 'scene', target: 'scenes', on: (s, t) => !!t && (s.studio ? s.scene === t : s.program === t) },
  stream: { do: 'toggle-stream', on: (s) => s.streaming },
  record: { do: 'toggle-record', on: (s) => s.recording },
  mute: { do: 'toggle-mute', target: 'audio', on: (s, t) => (s.audio || []).some((a) => a.name === t && a.muted) },
  replay: { do: 'save-replay' },
  marker: { do: 'marker' },
  draw: { do: 'toggle-draw', on: (s) => s.drawing },
  brb: { do: 'brb', on: (s) => s.brb },
  sound: { do: 'play-sound', target: 'sounds' },
  source: { do: 'toggle-source', target: 'sources' },
  transition: { do: 'transition' },
};

function actionFor(uuid) {
  if (typeof uuid !== 'string' || !uuid.startsWith(PREFIX)) return null;
  const name = uuid.slice(PREFIX.length);
  return Object.prototype.hasOwnProperty.call(ACTIONS, name) ? ACTIONS[name] : null;
}

// The names a key's settings can choose from, out of Capture's state.
function choices(state, list) {
  if (!state || !list) return [];
  if (list === 'audio') return (state.audio || []).map((a) => a.name);
  return Array.isArray(state[list]) ? state[list].slice() : [];
}

module.exports = { ACTIONS, PREFIX, actionFor, choices };
