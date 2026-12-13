#!/usr/bin/env python3
"""Read-only BMW NBT telemetry & localization probe over SSH (ENET).

Run once after ENET cable + SSH root access are ready. Never writes to the head unit.
Collects into local/car-probe/ (gitignored):
  - System / firmware / I-Stufe / HMI language info
  - Stock plugin *_Texts.zip language filenames (verifies Chinese locale code on this car)
  - HmiMain3D CDS property strings for navigation.GPS* / driving.* / sensors.* (Route A)
  - QNX /dev nodes, running nav/sensor processes, and DSI service names (Route B)
  - Optional --fetch-hmi-libs: copies libAppFramework.A.so & libCoreFramework.A.so into local/hmi-libs/

Usage:
  python3 scripts/probe_car_telemetry.py [--host 169.254.199.99] [--out local/car-probe] [--fetch-hmi-libs]
"""
import argparse
import getpass
import sys
import time
from pathlib import Path

try:
    import paramiko
except ImportError:
    paramiko = None

ROOT = Path(__file__).resolve().parents[1]

PROBES = [
    ("01_system.txt",
     "uname -a; echo '--- /etc/version ---'; cat /etc/version /opt/hmi/etc/*version* 2>/dev/null; "
     "echo '--- mount ---'; mount; echo '--- df ---'; df -h 2>/dev/null"),
    ("02_plugins_and_lang.txt",
     "ls -la /opt/hmi/data/ro/Plugins /var/opt/hmi/data/rw/Plugins 2>/dev/null; "
     "echo '--- stock Texts.zip members ---'; "
     "for z in /opt/hmi/data/ro/Plugins/*/*Texts*.zip; do "
     "  echo \"== $z\"; unzip -l \"$z\" 2>/dev/null || ls -l \"$z\"; "
     "done"),
    ("03_processes_and_dev.txt",
     "echo '--- pidin (nav/gps/sensor/hmi/most/dsi) ---'; "
     "pidin -F '%a %b %n' 2>/dev/null | grep -i -e nav -e gps -e sens -e hmi -e most -e dsi -e can -e dr -e pos -e v850 -e kombi; "
     "echo '--- /dev ---'; ls -la /dev /dev/ser* /dev/i2c* /dev/shmem 2>/dev/null"),
    ("04_dsi_services.txt",
     "echo '--- DSI configs / service names ---'; "
     "ls -la /opt/sys/etc /opt/nav/etc /opt/hmi/etc /etc/system/config 2>/dev/null; "
     "grep -r -i -e 'GPS' -e 'Position' -e 'Sensor' -e 'Wheel' -e 'DeadReck' -e 'NavDR' -e 'Location' "
     "/opt/sys/etc /opt/nav/etc /opt/hmi/etc 2>/dev/null | sed -n '1,200p'"),
    ("05_cds_properties.txt",
     "echo '--- HmiMain3D CDS navigation/driving/sensors strings ---'; "
     "HMI=''; for p in /opt/hmi/bin/HmiMain3D /opt/hmi/ID4/bin/HmiMain3D /opt/hmi/ID5/bin/HmiMain3D; do "
     "  test -f \"$p\" && HMI=\"$p\" && break; "
     "done; echo \"HMI=$HMI\"; "
     "if test -n \"$HMI\"; then "
     "  strings \"$HMI\" 2>/dev/null | grep -E '^(navigation|driving|sensors)\\.[A-Za-z0-9_]+$' | sort -u; "
     "fi"),
    ("06_nav_binaries_and_libs.txt",
     "ls -la /opt/nav/bin /opt/nav/lib /opt/sys/bin /opt/sys/lib /opt/hmi/lib 2>/dev/null | "
     "grep -i -e nav -e gps -e sens -e dr -e dsi -e AppFramework -e CoreFramework -e kombi -e hud"),
    ("07_runtime_ram_files.txt",
     "ls -la /fs/ram3/nbt-* /fs/ram3/nbt-aa-native 2>/dev/null; "
     "for f in /fs/ram3/nbt-aa-state /fs/ram3/nbt-aa-trip /fs/ram3/nbt-car-gps /fs/ram3/nbt-aa-tripkombi; do "
     "  if test -f \"$f\"; then echo \"== $f\"; cat \"$f\"; fi; "
     "done"),
]


def ssh_exec(client, cmd, timeout=60):
    chan = client.get_transport().open_session(timeout=20)
    chan.settimeout(timeout)
    chan.exec_command(cmd)
    chan.shutdown_write()
    out, err = bytearray(), bytearray()
    deadline = time.monotonic() + timeout
    while True:
        while chan.recv_ready():
            out.extend(chan.recv(65536))
        while chan.recv_stderr_ready():
            err.extend(chan.recv_stderr(65536))
        if chan.exit_status_ready() and not chan.recv_ready() and not chan.recv_stderr_ready():
            break
        if time.monotonic() > deadline:
            chan.close()
            return -1, bytes(out), b"TIMEOUT\n" + bytes(err)
        time.sleep(0.02)
    rc = chan.recv_exit_status()
    chan.close()
    return rc, bytes(out), bytes(err)


def main():
    parser = argparse.ArgumentParser(description="Read-only BMW NBT telemetry & localization probe")
    parser.add_argument("--host", default="169.254.199.99", help="NBT IP address (default: 169.254.199.99)")
    parser.add_argument("--port", type=int, default=22, help="SSH port (default: 22)")
    parser.add_argument("--user", default="root", help="SSH username (default: root)")
    parser.add_argument("--out", default=str(ROOT / "local" / "car-probe"), help="Output directory")
    parser.add_argument("--fetch-hmi-libs", action="store_true",
                        help="Also copy libAppFramework.A.so and libCoreFramework.A.so to local/hmi-libs/")
    args = parser.parse_args()

    if paramiko is None:
        sys.exit('Missing paramiko. Install with: pip3 install "paramiko>=3.4,<4"')

    pw_file = ROOT / "local" / "password.txt"
    if pw_file.is_file():
        password = pw_file.read_text(encoding="utf-8").strip()
        print("Using password from local/password.txt")
    else:
        password = getpass.getpass("SSH password for %s@%s: " % (args.user, args.host))

    client = paramiko.SSHClient()
    client.set_missing_host_key_policy(paramiko.AutoAddPolicy())
    print("Connecting to %s@%s:%d ..." % (args.user, args.host, args.port))
    try:
        client.connect(args.host, port=args.port, username=args.user, password=password,
                       look_for_keys=False, allow_agent=False, timeout=20, banner_timeout=60, auth_timeout=60)
    except Exception as exc:
        hint = " (若使用 U 盘临时解锁，请加 --port 31；或先运行 python3 scripts/check_nbt_ssh.py 检查端口，详见 docs/CN-SSH-UNLOCK.md)"
        sys.exit("SSH connection failed (%s:%d): %s%s" % (args.host, args.port, exc, hint))

    out_dir = Path(args.out)
    out_dir.mkdir(parents=True, exist_ok=True)
    try:
        for fname, cmd in PROBES:
            print("  probing %s ..." % fname, flush=True)
            rc, out, err = ssh_exec(client, cmd)
            target = out_dir / fname
            content = out.decode("utf-8", "replace")
            if err:
                content += "\n--- stderr (rc=%d) ---\n" % rc + err.decode("utf-8", "replace")
            target.write_text(content, encoding="utf-8")
            print("    saved %s (%d bytes)" % (target, len(content)))

        if args.fetch_hmi_libs:
            libs_dir = ROOT / "local" / "hmi-libs"
            libs_dir.mkdir(parents=True, exist_ok=True)
            for lib in ("libAppFramework.A.so", "libCoreFramework.A.so"):
                print("  fetching /opt/hmi/lib/%s ..." % lib, flush=True)
                rc, data, err = ssh_exec(client, "cat /opt/hmi/lib/%s" % lib, timeout=120)
                if rc != 0 or not data:
                    print("    FAILED (%d): %s" % (rc, err.decode("utf-8", "replace").strip()))
                else:
                    dest = libs_dir / lib
                    dest.write_bytes(data)
                    print("    saved %s (%d bytes)" % (dest, len(data)))
    finally:
        client.close()

    print("\nProbe complete. Inspect files in: %s" % out_dir)


if __name__ == "__main__":
    main()
