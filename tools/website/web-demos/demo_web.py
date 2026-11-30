#!/usr/bin/env python3
"""Writes docs/website/data/demo_web.yaml (which demos the website offers to play) from a web build's export logs.

    demo_web.py LOGS_DIR [ID=reason ...]

LOGS_DIR: build.sh's $WORK/logs. Every demo page that is not a game and has an export there is offered; ID=reason
keeps one off with the reason shown on its page. A demo without an export keeps no entry unless it is in KEPT_OFF.
"""
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
TARGETS = {'template': 'starter_game', 'showcase': 'khy_demo'}
# What a visitor should know before pressing Play, past what every web build shares (layouts/demos/single.html).
NOTES = {
    'template': 'In the browser this page runs the playground: the starter player with every move.',
    'crowd-demo': 'The town takes a minute or more to appear, and is smaller than on a PC.',
    'farm-demo': 'The field is bare here, and the dog and the fox are made of blocks.',
    'unity-import-demo': 'It imports paid Unity Asset Store packs, which stay out: only the mannequin and an explanation show.',
    'retarget-proof': 'Only the free (CC0) animations and bodies are here, so there are fewer figures than on a PC with the art.',
    'first-lua-game': 'To start a round, press E at the green stand in front of you (on a phone, tap the button there).',
    'rollback-fight': 'Online matches need the desktop version; the bot, two players and the rollback test work.',
}
KEPT_OFF = {'scribble-dungeon': 'there is no game in it yet, only its project folder.'}


def main():
    logs = Path(sys.argv[1])
    off = dict(KEPT_OFF, **dict(a.split('=', 1) for a in sys.argv[2:]))
    pages = json.loads((ROOT / 'docs/website/data/demos.json').read_text(encoding='utf-8'))
    out = ['# Which demos run in a browser, written by tools/website/web-demos/demo_web.py from the web builds. url: playable',
           '# on the page; blocked: why not. The games ship as downloads, not here.']
    playable = 0
    for page in sorted(pages, key=lambda p: p['id']):
        key = page['id']
        if page['kind'] == 'game':
            continue
        if key in off:
            out += [f'{key}:', f'  blocked: {json.dumps(off[key])}']
            continue
        log = logs / ('playground.export.log' if key == 'template' else f'{TARGETS.get(key, key.replace("-", "_"))}.export.log')
        text = log.read_text(errors='replace') if log.is_file() else ''
        found = re.search(r'download before it starts ([0-9.]+) MB.*then ([0-9.]+) MB', text)
        later = 'fonts, sounds and skies' if 'recorded sound(s)' in text else 'fonts and skies'
        if not found:
            sys.exit(f'{key}: no export in {log.name} (give "{key}=reason" to keep it off)')
        url = 'play/game/index.html' if key == 'template' else f'play/game/all/{key}/index.html'
        out += [f'{key}:', f'  url: "{url}"',
                f'  size: "{found[1]} MB to start, then about {float(found[2]):.0f} MB of {later} (shared by all the demos) while it runs"']
        if key in NOTES:
            out.append(f'  note: {json.dumps(NOTES[key])}')
        playable += 1
    (ROOT / 'docs/website/data/demo_web.yaml').write_text('\n'.join(out) + '\n', encoding='utf-8')
    print(f'demo_web.yaml: {playable} playable, {len(off)} kept off')


if __name__ == '__main__':
    main()
