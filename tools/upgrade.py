"""Merge the retired preview into Notzy. Runs only during a side-by-side upgrade."""
import fcntl
import json
import os
import re
import tempfile
import uuid
from pathlib import Path

KEY = re.compile(r'[0-9a-f]{32}')


def read_index(folder):
    for name in ('session.json', 'session.json.bak'):
        try:
            state = json.loads((folder / name).read_bytes())
            tabs = state['tabs']
            ids = {t['id'] for t in tabs if KEY.fullmatch(t['id'])}
            if isinstance(tabs, list) and len(ids) == len(tabs):
                return state
        except (ValueError, TypeError, KeyError, FileNotFoundError):
            continue
    if any(folder.glob('session.json*')):
        raise ValueError(f'Cannot read either index in {folder}. Original sessions retained.')
    return {'tabs': []}


def records(folder, state):
    tabs = list(state['tabs'])
    ids = {t['id'] for t in tabs}
    for file in folder.glob('*.txt'):
        if KEY.fullmatch(file.stem) and file.stem not in ids:
            tabs.append({'id': file.stem, 'modified': True})
    for i, tab in enumerate(tabs):
        file = folder / (tab['id'] + '.txt')
        if file.is_symlink():
            raise ValueError(f'Unexpected link in {folder}')
        data = file.read_bytes() if file.is_file() else None
        if data is None and (tab.get('modified') or not tab.get('path')):
            raise ValueError(f'Missing draft in {folder}. Original sessions retained.')
        if data is not None:
            data.decode('utf-8')
        if not data and not tab.get('path'):
            continue
        yield i, dict(tab), data


def combine(primary, preview, output):
    base = read_index(primary)
    trial = read_index(preview)
    settings = {**trial, **base}
    entries, seen, paths = [], {}, {}
    current = None
    for folder, state in ((primary, base), (preview, trial)):
        for i, tab, data in records(folder, state):
            key = tab['id']
            path = tab.get('path')
            prior = seen.get(key) or (paths.get(path) if path else None)
            if prior is not None:
                # Identical copies share one tab. Divergent edits remain separate
                # and only one of them may write to the original filename.
                previous, old_data = prior
                if previous.get('path') == path and old_data == data:
                    continue
                if path and path == previous.get('path'):
                    if data is None:
                        continue
                    tab['path'] = ''
                key = tab['id'] = uuid.uuid4().hex
            if data is not None:
                with (output / (key + '.txt')).open('xb') as f:
                    f.write(data)
                    f.flush()
                    os.fsync(f.fileno())
                tab['modified'] = True
            seen[key] = (tab, data)
            if tab.get('path'):
                paths[tab['path']] = (tab, data)
            if i == state.get('current', 0) and current is None:
                current = len(entries)
            entries.append(tab)
    settings.update(tabs=entries, current=current or 0, version=2)
    encoded = json.dumps(settings, indent=2).encode()
    for name in ('session.json', 'session.json.bak'):
        with (output / name).open('xb') as f:
            f.write(encoded)
            f.flush()
            os.fsync(f.fileno())
    return len(entries)


def upgrade(root):
    app = root / 'notzy'
    preview = root / 'notzy-native'
    primary = app / 'session'
    if not (preview / 'session').is_dir():
        return
    if any(p.is_symlink() for p in (app, primary, preview, preview / 'session')):
        raise ValueError('Session paths must be real directories.')
    for folder in (primary, preview / 'session'):
        if (folder / 'session.lock').exists():
            raise ValueError(f'Close Notzy before upgrading. Found a lock in {folder}')
    app.mkdir(mode=0o700, exist_ok=True)
    with (app / 'session.lock').open('ab') as lock:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        with tempfile.TemporaryDirectory(dir=app, prefix='.merge-') as stage:
            output = Path(stage) / 'session'
            output.mkdir(mode=0o700)
            count = combine(primary, preview / 'session', output)
            backup = Path(tempfile.mkdtemp(prefix='before-merge-', dir=app))
            try:
                if primary.exists():
                    primary.rename(backup / 'session')
                preview.rename(backup / 'notzy-native')
                output.rename(primary)
            except OSError:
                if (backup / 'notzy-native').exists():
                    (backup / 'notzy-native').rename(preview)
                if (backup / 'session').exists():
                    (backup / 'session').rename(primary)
                raise
            print(f'Merged {count} tabs. Originals saved in {backup}')


if __name__ == '__main__':
    try:
        upgrade(Path(os.environ.get('XDG_DATA_HOME') or Path.home() / '.local/share'))
    except BlockingIOError:
        raise SystemExit('Close the previous Notzy before upgrading.')
    except (OSError, ValueError) as error:
        raise SystemExit(str(error))
