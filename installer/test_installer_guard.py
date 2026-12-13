# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Valentin Radu
"""Host test for the installer command safety guard: python3 installer/test_installer_guard.py."""
import hashlib
import json
import os
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import nbt_aa_installer as m  # noqa: E402

FAILED = []


def check(ok, what):
    print(('ok    ' if ok else 'FAIL  ') + what)
    if not ok:
        FAILED.append(what)


class StandIn(m.Nbt):
    """In-memory head unit stand-in; ls includes '.' and '..' as QNX does for root."""

    def __init__(self, dry_run=False):
        self.log = lambda text: None
        self.root = ''
        self.dry_run = dry_run
        self.files = {m.RT_DIR + '/logs/native.log': b'ok\n'}
        self.sent = []

    def execute(self, command, stdin, timeout, check):
        self.sent.append(command)
        words = command.split()
        if command.startswith('cat > '):
            self.files[command[7:-1]] = bytes(stdin)
            return 0, b'', b''
        if command.startswith("cat '"):
            path = command[5:-1]
            return (0, self.files[path], b'') if path in self.files else (1, b'', b'')
        if 'mv ' in command and command.startswith('chmod'):
            tmp, target = command.split("'")[3], command.split("'")[5]
            self.files[target] = self.files.pop(tmp)
            return 0, b'', b''
        if words and words[0] == 'ls' and len(words) == 2:
            folder = command[4:-1]
            names = sorted({p[len(folder) + 1:].split('/')[0] for p in self.files if p.startswith(folder + '/')})
            return 0, ('\n'.join(['.', '..'] + names) + '\n').encode(), b''
        if command.startswith('uname -s'):
            return 0, b'QNX\nx86pc\n6.5.0\n', b''
        if command.startswith('test -d /opt/hmi/ID5') or command.startswith('test -e'):
            return 1, b'', b''
        return 0, b'', b''

    def close(self):
        pass


# Use a temporary synthetic payload when installer/payload/manifest.json has not been built yet.
_tmp_payload = None
if not (m.payload_dir() / 'manifest.json').exists():
    _tmp_payload = tempfile.TemporaryDirectory()
    pdir = Path(_tmp_payload.name)
    files = []
    for src_name, target, mode, body in (
        ('boot.sh', m.RT_DIR + '/boot.sh', '700', b'#!/bin/sh\necho ok\n'),
        ('NbtAndroidAuto.manifest', m.PLUGIN_DIR + '/NbtAndroidAuto.manifest', '644', b'manifest\n'),
    ):
        (pdir / src_name).write_bytes(body)
        files.append({'source': src_name, 'target': target, 'mode': mode,
                      'sha256': hashlib.sha256(body).hexdigest()})
    (pdir / 'manifest.json').write_text(json.dumps({'version': 'test-1', 'files': files}), encoding='utf-8')
    m.payload_dir = lambda: pdir

# --- install, uninstall, logs through the guard
unit = StandIn()
try:
    m.install(unit, lambda text: None)
    check(True, 'install: every command passed the check (%d sent)' % len(unit.sent))
except m.InstallError as exc:
    check(False, 'install: %s' % exc)

check(m.RT_DIR + '/boot.sh' in unit.files, 'install: runtime file written')
check(m.PLUGIN_DIR + '/NbtAndroidAuto.manifest' in unit.files, 'install: plugin manifest written')

names = m.listing(unit, m.RT_DIR + '/logs')
check(names == ['native.log'], "listing filters '.' and '..': %s" % names)

for name, call in (('uninstall', lambda u: m.uninstall(u, lambda t: None)),
                   ('logs', lambda u: m.save_logs(u, lambda t: None, os.path.join(tempfile.mkdtemp(), 'l.zip')))):
    unit = StandIn()
    try:
        call(unit)
        check(True, '%s: every command passed the check (%d sent)' % (name, len(unit.sent)))
    except m.InstallError as exc:
        check(False, '%s: %s' % (name, exc))

# --- dry run sends only read-only commands
unit = StandIn(dry_run=True)
m.install(unit, lambda text: None)
changing = [c for c in unit.sent if not m.reads_only(c)]
check(not changing and unit.sent, 'dry run: %d commands sent, all reading; nothing changing: %s'
      % (len(unit.sent), changing))
check(m.RT_DIR + '/boot.sh' not in unit.files, 'dry run: nothing written')

# --- refused commands
S = m.RT_DIR
for command in [
    "rm -rf '%s/.'" % S, "rm -rf '%s/..'" % S, "rm -rf '%s/../..'" % S, 'rm -rf /var/opt/hmi/data/rw',
    "rm -f '/opt/sys/bin/HmiMain3D'", 'cd /tmp && rm -f x', "rm -f '%s/'*.log" % S, 'rm -rf $R',
    'slay natp', 'slay -f -Q -s TERM io-nme', "echo x > '/etc/passwd'",
    "mv '%s/a' '/opt/sys/a'" % m.RT_DIR, "cd '%s' && rm -f '../Plugins'" % m.RT_DIR, 'rm -rf .',
    "touch '/var/opt/hmi/data/rw/NbtAndroidAutoRTx'", 'chmod 777 /', "mkdir -p '%s/../x'" % m.RT_DIR,
    'reboot', 'dd if=/dev/zero of=/dev/hd0', "rm -rf '%s/x';reboot;'y'" % S,
    "(cd '%s');rm -rf /opt" % m.RT_DIR, 'true&&(rm -rf /opt)', 'echo x >| /etc/passwd',
    'echo x &> /etc/passwd', 'echo x >&/etc/passwd', 'cat "$(rm -rf /opt)"', 'test -e "`reboot`"',
    "rm -rf '%s/x' '&&' cat /opt" % S, 'slay natp native_service', 'slay -f -Q -s TERM natp native_service',
    "cd '%s' || rm -f 'x'" % m.RT_DIR, "(cd '%s') && rm -f 'x'" % m.RT_DIR, "cd '%s'; rm -f 'x'" % m.RT_DIR,
]:
    problem = m.refused(command)
    check(problem is not None, 'refused %-56s %s' % (command, problem))

for command in [
    "rm -rf '%s/old'" % S, "rm -r '%s'" % m.PLUGIN_DIR,
    'slay -f -Q -s TERM native_service', "cd '%s' && rm -f 'boot.sh' 'VERSION'" % m.RT_DIR,
    "test -f '%s/vid.dpi' || echo 100 > '%s/vid.dpi'" % (m.RT_DIR, m.RT_DIR),
    "cksum '%s/boot.sh' 2>/dev/null" % S, "cd '%s' && rm -f 'a' && rm -f 'b'" % m.RT_DIR,
    'uname -a; pidin 2>&1 | grep -e native_service', "cat '%s/logs/a$(b)`c`'" % m.RT_DIR,
    'sloginfo 2>/dev/null | tail -3000',
]:
    check(m.refused(command) is None, 'allowed %s' % command)

if _tmp_payload is not None:
    _tmp_payload.cleanup()

print('FAILED: %d' % len(FAILED) if FAILED else 'all passed')
sys.exit(1 if FAILED else 0)
