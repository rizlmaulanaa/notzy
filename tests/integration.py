"""Exercise upgrades, real launchers and file forwarding in isolated profiles."""
import base64
import json
import os
import struct
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
from upgrade import upgrade


def wait_until(condition):
    for _ in range(160):
        if condition():
            return
        time.sleep(.05)
    raise AssertionError("Timed out waiting for editor")


def geometry(w, h):
    rect = [0, 0, w - 1, h - 1]
    raw = struct.pack('>IHH4i4iiBBi4i', 0x01d9d0cb, 3, 0, *rect, *rect, 0, 0, 0, 1745, *rect)
    return base64.b64encode(raw).decode()


def test_startup(binary):
    with tempfile.TemporaryDirectory() as d:
        root = Path(d)
        display = root / 'display.json'
        display.write_text(json.dumps({'screens': [{'width': 1745, 'height': 981, 'logicalDpi': 96}]}))
        env = dict(os.environ, HOME=d, XDG_DATA_HOME=d, XDG_CONFIG_HOME=d, XDG_CACHE_HOME=d,
                   QT_QPA_PLATFORM=f'offscreen:configfile={display}', QT_FORCE_STDERR_LOGGING='1')
        session = root / 'notzy/session'
        session.mkdir(parents=True)
        index = session / 'session.json'
        index.write_text(json.dumps({'geometry': geometry(887, 505), 'opacity': 80, 'tabs': []}))
        proc = subprocess.Popen([binary], env=env)
        try:
            wait_until(lambda: json.loads(index.read_text()).get('version') == 3)
            prefs = root / 'notzy/settings.json'
            state = json.loads(prefs.read_text())
            assert state == json.loads(prefs.with_suffix('.json.bak').read_text())
            assert not {'geometry', 'opacity', 'font', 'theme'}.intersection(json.loads(index.read_text()))
            assert 'tabs' not in state and 'recent' not in state
            x, y, r, b = struct.unpack_from('>4i', base64.b64decode(state['geometry']), 50)
            assert (r-x+1, b-y+1) == (887, 505)
            assert state['opacity'] == 80
            for i in range(2):
                path = root / f'contoh {i}.txt'
                path.write_text('hello 😀' if not i else ('x'*63+'\n')*20000)
                subprocess.run([binary, path], env=env, timeout=5, check=True)
                wait_until(lambda: any(t['path'] == str(path) for t in json.loads(index.read_text())['tabs']))
            assert len(json.loads(index.read_text())['tabs']) == 2
            assert proc.poll() is None
            assert not (root / 'notzy-native').exists()
        finally:
            proc.terminate()
            proc.wait(timeout=5)


def test_merge():
    with tempfile.TemporaryDirectory() as d:
        root = Path(d)
        old = root / 'notzy/session'
        trial = root / 'notzy-native/session'
        for folder, texts in ((old, ['', 'abc', 'left']), (trial, ['new', 'abc', 'right'])):
            folder.mkdir(parents=True)
            entries = []
            for letter, text in zip('abc', texts):
                key = letter * 32
                (folder / (key+'.txt')).write_text(text)
                entries.append({'id': key, 'modified': True})
            (folder / 'session.json').write_text('{broken')
            (folder / 'session.json.bak').write_text(json.dumps({'tabs': entries}))
        upgrade(root)
        upgrade(root)
        assert not trial.exists()
        assert sorted(p.read_text() for p in old.glob('*.txt')) == ['abc', 'left', 'new', 'right']
        assert len(json.loads((old / 'session.json').read_text())['tabs']) == 4
        backup, = (root / 'notzy').glob('before-merge-*')
        assert (backup / 'session' / ('c'*32+'.txt')).read_text() == 'left'
        assert (backup / 'notzy-native/session' / ('c'*32+'.txt')).read_text() == 'right'
        assert (old / 'session.json').read_bytes() == (old / 'session.json.bak').read_bytes()


if __name__ == '__main__':
    test_merge()
    test_startup(ROOT / 'build/notzy')
    print('Session merge, startup size, file forwarding and async open passed.')
