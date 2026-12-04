"""Guarded install for the isolated menu candidate. Default is verify-only.

Uses the existing installed.json as the baseline. --install writes a matched
DLL/host pair, locally extracted cursor and the four agreed test settings.
--rollback restores that transaction. The original installer remains untouched.
"""
import argparse
import datetime
import hashlib
import json
import pathlib
import re
import subprocess
import sys
import uuid

GAME_HASH = '8266B6B4A5BF25F2F4E8DE068AA3720F6289C962BB1C2BB70A7B1C111BA510A1'
FILES = ('atidxx32.dll', 'DeusExHRVR/DeusExHRVRHost.exe',
         'DeusExHRVR-menu.cursor', 'DeusExHRVR.ini')


def digest(data):
    return hashlib.sha256(data).hexdigest().upper()


def read_optional(path):
    return path.read_bytes() if path.exists() else None


def atomic(path, data):
    temp = path.with_name(path.name+'.menu-tmp-'+uuid.uuid4().hex)
    try:
        temp.write_bytes(data)
        temp.replace(path)
    finally:
        if temp.exists():
            temp.unlink()


def closed():
    code = 'if(Get-Process DXHRDC,DeusExHRVRHost -ErrorAction SilentlyContinue){exit 1}'
    if subprocess.run(['powershell', '-NoProfile', '-NonInteractive', '-Command', code],
                      creationflags=subprocess.CREATE_NO_WINDOW).returncode:
        raise ValueError('Close the game and companion before installing or rolling back')


def test_settings(data):
    if not data.startswith(b'[VR]') or b'\x00' in data:
        raise ValueError('Expected the existing BOM-free INI starting with [VR]')
    lines = data.splitlines(keepends=True)
    endings = b'\r\n' if b'\r\n' in data else b'\n'
    keys = {b'developermenu': (b'DeveloperMenu', b'1'),
            b'nativemenucursor': (b'NativeMenuCursor', b'1'),
            b'menutranslucency': (b'MenuTranslucency', b'0'),
            b'menucursorsuppression': (b'MenuCursorSuppression', b'1')}
    seen = set()
    end = next((i for i, line in enumerate(lines[1:], 1)
                if line.lstrip().startswith(b'[')), len(lines))
    for i in range(1, end):
        match = re.match(rb'(\s*)([^;#=\s]+)(\s*=\s*)([^;#\r\n]*)(.*)', lines[i])
        if not match or match[2].lower() not in keys:
            continue
        key = match[2].lower()
        if key in seen:
            raise ValueError('Duplicate test setting in [VR]')
        seen.add(key)
        suffix = lines[i][match.end(4):]
        trailing = re.search(rb'\s*$', match[4])[0]
        lines[i] = match[1]+match[2]+match[3]+keys[key][1]+trailing+suffix
    additions = [name+b'='+value+endings for key, (name, value) in keys.items() if key not in seen]
    if additions and end and not lines[end-1].endswith((b'\r', b'\n')):
        lines[end-1] += endings
    lines[end:end] = additions
    return b''.join(lines)


def targets(root):
    root = root.resolve()
    result = {}
    for name in FILES:
        path = (root/name).resolve()
        if not path.is_relative_to(root) or path == root:
            raise ValueError('Install target escapes game directory')
        result[name] = path
    return result


def transact(root, payload, state_file, new_state, folder, before, old_state, receipt_data=None):
    """All four files and state, or restore the byte-exact prior state on failure."""
    paths = targets(root)
    folder.mkdir(parents=True, exist_ok=False)
    backup = folder/'backup'
    backup.mkdir()
    for name, data in before.items():
        if data is not None:
            dest = backup/name
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(data)
            if dest.read_bytes() != data:
                raise ValueError('Backup verification failed')
    if state_file.read_bytes() != old_state or any(read_optional(paths[n]) != before[n] for n in FILES):
        raise ValueError('Installed baseline changed during preparation')
    if receipt_data is not None:
        atomic(folder/'receipt.json', receipt_data)
    touched = []
    try:
        for name in FILES:
            touched.append(name)
            if payload[name] is None:
                if paths[name].exists():
                    paths[name].unlink()
            else:
                atomic(paths[name], payload[name])
            if read_optional(paths[name]) != payload[name]:
                raise ValueError('Installed file verification failed: '+name)
        atomic(state_file, new_state)
        if state_file.read_bytes() != new_state:
            raise ValueError('State verification failed')
    except BaseException:
        for name in reversed(touched):
            if before[name] is None:
                if paths[name].exists():
                    paths[name].unlink()
            else:
                atomic(paths[name], before[name])
        atomic(state_file, old_state)
        if any(read_optional(paths[n]) != before[n] for n in FILES):
            raise RuntimeError('Rollback verification failed; backups: '+str(backup))
        raise


def json_bytes(value):
    return (json.dumps(value, indent=2)+'\n').encode('utf-8')


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--game', type=pathlib.Path, required=True)
    p.add_argument('--state', type=pathlib.Path, required=True)
    p.add_argument('--build', type=pathlib.Path)
    p.add_argument('--signatures', type=pathlib.Path)
    mode = p.add_mutually_exclusive_group()
    mode.add_argument('--install', action='store_true')
    mode.add_argument('--rollback', action='store_true')
    args = p.parse_args()
    closed()
    if digest((args.game/'DXHRDC.exe').read_bytes()) != GAME_HASH:
        raise ValueError('Unexpected game executable')
    paths = targets(args.game)
    before = {n: read_optional(v) for n, v in paths.items()}
    old_state = args.state.read_bytes()
    state = json.loads(old_state.decode('utf-8-sig'))
    if digest(before[FILES[0]]) != state['dll'] or digest(before[FILES[1]]) != state['host']:
        raise ValueError('Installed DLL/host do not match the baseline record')
    stamp = datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%d-%H%M%S')+'-'+uuid.uuid4().hex[:8]
    folder = args.state.parent/'installs'/('menu-'+stamp)
    if args.rollback:
        receipt = json.loads(pathlib.Path(state['receipt']).read_text(encoding='utf-8-sig'))
        if receipt.get('kind') != 'menu-transaction':
            raise ValueError('Use the original rollback for this legacy receipt')
        if str(args.game.resolve()) != receipt['game']:
            raise ValueError('Receipt belongs to a different game directory')
        payload = {}
        for name in FILES:
            info = receipt['files'][name]
            if (digest(before[name]) if before[name] is not None else None) != info['installed']:
                raise ValueError('File changed since install; preserving current contents: '+name)
            data = (pathlib.Path(receipt['backup'])/name).read_bytes() if info['previous'] else None
            if (digest(data) if data is not None else None) != info['previous']:
                raise ValueError('Backup mismatch: '+name)
            payload[name] = data
        closed()
        transact(args.game, payload, args.state, bytes.fromhex(receipt['previousState']), folder, before, old_state)
        print('Restored prior DLL, companion, cursor and INI; restored prior installation record.')
        return
    if not args.build or not args.signatures:
        p.error('--build and --signatures are required for verification/install')
    repo = pathlib.Path(__file__).resolve().parent.parent
    def git(*words):
        return subprocess.check_output(['git', '-C', str(repo), *words], text=True).strip()
    if git('status', '--porcelain'):
        raise ValueError('Commit the combined source first')
    built = json.loads((args.build/'built.json').read_text(encoding='utf-8'))
    if built['tree'] != git('rev-parse', 'HEAD^{tree}') or built.get('gameCodeChecks', 0) < 24:
        raise ValueError('Build receipt does not match saved source/checks')
    subprocess.run([sys.executable, str(args.signatures), str(repo/'src')], check=True)
    payload = {FILES[0]: (args.build/'build-x86/bin/atidxx32.dll').read_bytes(),
               FILES[1]: (args.build/'build-x64/bin/DeusExHRVRHost.exe').read_bytes(),
               FILES[2]: (args.build/'DeusExHRVR-menu.cursor').read_bytes(),
               FILES[3]: test_settings(before[FILES[3]])}
    if digest(payload[FILES[0]]) != built['dll'] or digest(payload[FILES[1]]) != built['host']:
        raise ValueError('Build binaries changed')
    if len(payload[FILES[2]]) != 65544 or payload[FILES[2]][:8] != b'DXHRCSR1':
        raise ValueError('Invalid cursor cache')
    receipt = {'kind': 'menu-transaction', 'game': str(args.game.resolve()),
               'backup': str((folder/'backup').resolve()), 'previousState': old_state.hex(),
               'commit': git('rev-parse', 'HEAD'), 'transport': built['transport'],
               'files': {n: {'previous': digest(before[n]) if before[n] is not None else None,
                             'installed': digest(payload[n])} for n in FILES}}
    if not args.install:
        print('VERIFIED: combined committed build, matched pair, installed baseline and cursor.\n'
              'Prepared settings: DeveloperMenu=1, NativeMenuCursor=1, MenuTranslucency=0, MenuCursorSuppression=1.\n'
              'No installed files or settings changed.')
        return
    closed()
    new_state = json_bytes({'dll': built['dll'], 'host': built['host'],
                           'commit': receipt['commit'], 'receipt': str((folder/'receipt.json').resolve())})
    transact(args.game, payload, args.state, new_state, folder, before, old_state, json_bytes(receipt))
    print('Installed combined menu build, local cursor and test settings. Receipt: '+str(folder/'receipt.json'))


if __name__ == '__main__':
    main()
