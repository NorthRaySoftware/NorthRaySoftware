#!/usr/bin/env python3
"""Draws the Stream Deck plug-in's icons (Capture 0.34) as SVG, in code, and writes its manifest.json.

    tools/capture/streamdeck-icons.py

Writes into apps/capture/streamdeck/com.northray.capture.sdPlugin/: imgs/actions/*.svg (the action list: white on
nothing, as Elgato asks), imgs/keys/*.svg (the keys, a second "-on" picture for keys with two states),
imgs/category.svg, and manifest.json with the version from apps/capture/VERSION. The plug-in's own icon (PNG, which
Stream Deck requires) is made from Capture's icon by tools/capture/streamdeck-plugin-icon.mjs.
"""
import json, os, pathlib

ROOT = pathlib.Path(__file__).resolve().parents[2]
PLUGIN = ROOT / 'apps/capture/streamdeck/com.northray.capture.sdPlugin'
NAVY, TEAL, RED, PURPLE, WHITE = '#0B1120', '#3FCF8E', '#E0566A', '#7A5CFF', '#FFFFFF'

# Each glyph: SVG drawing in a 144 × 144 box, using `c` for the colour. Simple shapes, stroked.
STROKE = 'stroke="{c}" stroke-width="8" stroke-linecap="round" stroke-linejoin="round"'
S = 'fill="none" ' + STROKE
GLYPHS = {
    'scene': f'<rect x="30" y="40" width="58" height="42" rx="6" {S}/><rect x="56" y="62" width="58" height="42" rx="6" fill="{{bg}}" {STROKE}/>',
    'stream': f'<circle cx="72" cy="72" r="9" fill="{{c}}"/><path d="M50 50a31 31 0 0 0 0 44M94 50a31 31 0 0 1 0 44M36 36a51 51 0 0 0 0 72M108 36a51 51 0 0 1 0 72" {S}/>',
    'record': '<circle cx="72" cy="72" r="30" fill="{c}"/>',
    'mute': f'<path d="M34 60h16l22-18v60L50 84H34z" {S}/><path d="M88 58a20 20 0 0 1 0 28M98 46a36 36 0 0 1 0 52" {S}/>',
    'mute-on': f'<path d="M34 60h16l22-18v60L50 84H34z" {S}/><path d="M88 58l24 28M112 58L88 86" {S}/>',
    'replay': f'<path d="M44 52a34 34 0 1 1-6 30" {S}/><path d="M36 36v20h20" {S}/><path d="M66 58v14l12 8" {S}/>',
    'marker': f'<path d="M46 112V32" {S}/><path d="M46 36h52l-12 18 12 18H46" {S}/>',
    'draw': f'<path d="M40 104l8-26 48-48 18 18-48 48z" {S}/><path d="M86 40l18 18" {S}/>',
    'brb': f'<path d="M38 56h56v24a28 28 0 0 1-56 0z" {S}/><path d="M94 62h6a12 12 0 0 1 0 24h-8" {S}/><path d="M56 28c-4 6 4 10 0 16M76 28c-4 6 4 10 0 16" {S}/>',
    'sound': f'<path d="M60 96V38l40-8v56" {S}/><circle cx="50" cy="96" r="12" fill="{{c}}"/><circle cx="90" cy="88" r="12" fill="{{c}}"/>',
    'source': f'<path d="M24 72s18-30 48-30 48 30 48 30-18 30-48 30-48-30-48-30z" {S}/><circle cx="72" cy="72" r="12" fill="{{c}}"/>',
    'transition': f'<rect x="18" y="48" width="34" height="48" rx="5" {S}/><rect x="92" y="48" width="34" height="48" rx="5" {S}/><path d="M60 72h22M74 63l9 9-9 9" {S}/>',
}

# The keys: name, what it does, the hotkey action, its second state's colour (None: one state).
ACTIONS = [
    ('scene', 'Switch scene', 'Switches Capture to a scene. Lights up while that scene is on.', TEAL),
    ('stream', 'Start or stop streaming', 'Starts or stops streaming (without the pre-live checklist). Red while live.', RED),
    ('record', 'Start or stop recording', 'Starts or stops recording. Red while recording.', RED),
    ('mute', 'Mute or unmute', 'Mutes or unmutes one of Capture\'s sounds. Red while muted.', RED),
    ('replay', 'Save the replay', 'Saves the replay buffer\'s last moments as a file.', None),
    ('marker', 'Add a marker', 'Adds a marker to the recording (a chapter in its MP4 copy).', None),
    ('draw', 'Draw on the stream', 'Turns drawing on the stream on or off.', PURPLE),
    ('brb', 'Be right back', 'Switches to your Be right back scene, and back again.', TEAL),
    ('sound', 'Play a sound', 'Plays one of your soundboard sounds.', None),
    ('source', 'Show or hide a source', 'Shows or hides a source in the scene that\'s live.', None),
    ('transition', 'Send the preview live', 'In studio mode, sends the preview scene live.', None),
]
TARGETS = {'scene', 'mute', 'sound', 'source'}


def svg(body, size=144):
    return f'<svg xmlns="http://www.w3.org/2000/svg" width="{size}" height="{size}" viewBox="0 0 144 144">{body}</svg>\n'


def glyph(name, colour, bg):
    return GLYPHS[name].replace('{c}', colour).replace('{bg}', bg)


def key(name, on_colour=None, on=False):
    bg = on_colour if on else NAVY
    fg = NAVY if on else WHITE
    g = glyph(name + '-on' if on and name + '-on' in GLYPHS else name, fg, bg)
    accent = '' if on else f'<rect x="0" y="136" width="144" height="8" fill="{TEAL}"/>'
    return svg(f'<rect width="144" height="144" fill="{bg}"/>{accent}{g}')


def main():
    version = (ROOT / 'apps/capture/VERSION').read_text().strip()
    for d in ('imgs/actions', 'imgs/keys'):
        (PLUGIN / d).mkdir(parents=True, exist_ok=True)
    for name, _, _, on in ACTIONS:
        (PLUGIN / f'imgs/actions/{name}.svg').write_text(svg(glyph(name, WHITE, 'none'), 20))
        (PLUGIN / f'imgs/keys/{name}.svg').write_text(key(name))
        if on:
            (PLUGIN / f'imgs/keys/{name}-on.svg').write_text(key(name, on, True))
    (PLUGIN / 'imgs/category.svg').write_text(svg(glyph('stream', WHITE, 'none'), 28))
    actions = []
    for name, label, tip, on in ACTIONS:
        a = {
            'UUID': f'com.northray.capture.{name}',
            'Name': label,
            'Icon': f'imgs/actions/{name}',
            'Tooltip': tip,
            'States': [{'Image': f'imgs/keys/{name}'}] + ([{'Image': f'imgs/keys/{name}-on'}] if on else []),
            'Controllers': ['Keypad'],
        }
        if on:
            a['DisableAutomaticStates'] = True
        a['PropertyInspectorPath'] = 'ui/inspector.html'
        actions.append(a)
    manifest = {
        '$schema': 'https://schemas.elgato.com/streamdeck/plugins/manifest.json',
        'Name': 'NorthRay Capture',
        'UUID': 'com.northray.capture',
        'Version': version + '.0',
        'Author': 'NorthRay Software project',
        'Description': 'Switch scenes, start and stop streaming and recording, mute, save replays and more in NorthRay Capture, '
                       'with each key showing what\'s on. Turn on Settings › Hotkeys › Stream Deck and other apps in Capture.',
        'Category': 'NorthRay Capture',
        'CategoryIcon': 'imgs/category',
        'Icon': 'imgs/plugin',
        'CodePath': 'bin/plugin.js',
        'Nodejs': {'Version': '20'},
        'SDKVersion': 2,
        'Software': {'MinimumVersion': '6.5'},
        'OS': [{'Platform': 'windows', 'MinimumVersion': '10'}],
        'Actions': actions,
    }
    (PLUGIN / 'manifest.json').write_text(json.dumps(manifest, indent=2, ensure_ascii=False) + '\n')
    print(f'{len(actions)} actions, version {manifest["Version"]}')


if __name__ == '__main__':
    main()
