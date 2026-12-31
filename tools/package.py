"""Packs dist/Greeneyes-Autoloot-<version>.zip, the one download for the normal install, Kiln and servers, from the release
build (build.bat first), and checks it (tools/kiln/build.ps1 -Check).
Usage: python tools/package.py <a released Greeneye zip, for its dbgcore.dll> [a Kiln folder to build the settings page
against: an older one than the game's, so that it runs there too]"""
import json, pathlib, shutil, subprocess, sys, zipfile
root = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(root.parent / 'GreeneyeLoader/tools'))
import linux_files
version = json.loads((root / 'mod.json').read_text())['version']
dll = (root / 'bin/loader/auto-loot.dll').read_bytes()
assert b'AutoLootTest' not in dll, 'a dev build'
files = {'README.txt': (root / 'dist/README.txt').read_bytes(),
         'THIRD-PARTY-LICENSES.txt': (root / 'dist/THIRD-PARTY-LICENSES.txt').read_bytes(),
         'dbgcore.dll': zipfile.ZipFile(sys.argv[1]).read('dbgcore.dll'),
         'greeneye/auto-loot/auto-loot.dll': dll,
         'greeneye/auto-loot/mod.json': (root / 'mod.json').read_bytes()}
files |= {name: pathlib.Path(path).read_bytes() for path, name in linux_files.entries()}
target = root / f'dist/AutoLoot-{version}.zip'
final = target.with_name(f'Greeneyes-Autoloot-{version}.zip')
final.unlink(missing_ok=True)  # an earlier pack of this version: the Kiln tools want exactly one
with zipfile.ZipFile(target, 'w', zipfile.ZIP_DEFLATED) as z:
    for name, data in files.items(): z.writestr(name, data)
out = root.parent / f'_release/auto-loot-{version}'
subprocess.run(['powershell', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', str(root.parent / 'tools/kiln/build.ps1'),
                '-Only', 'auto-loot-controls', '-SkipNative', '-Check', '-Out', str(out)] + (['-Kiln', sys.argv[2]] if len(sys.argv) > 2 else []), check=True)
shutil.copy2(out / 'Universal' / target.name, target)
with zipfile.ZipFile(target) as z:
    names = z.namelist()
    assert z.read('greeneye/auto-loot/auto-loot.dll') == dll and any(n.startswith('kiln/mods/auto-loot-controls/') for n in names)
# The Kiln tools know it by the project's name; the download carries the mod's.
with zipfile.ZipFile(target) as z, zipfile.ZipFile(final, 'w', zipfile.ZIP_DEFLATED) as o:
    for n in z.namelist():  # one README, ours: it has the steps for every way to play, Kiln included
        if n != 'Standalone-reference.txt': o.writestr(n, files['README.txt'] if n == 'README.txt' else z.read(n))
target.unlink()
print(final, final.stat().st_size)
