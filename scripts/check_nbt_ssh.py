#!/usr/bin/env python3
"""Read-only ENET & SSH preflight checker for BMW NBT (QNX 6.5).

Uses Python 3 standard library only for:
  1. Checking local ENET APIPA (169.254.x.x) interface routing
  2. Discovering the vehicle ZGW gateway IP & VIN via HSFZ UDP 6811 broadcast
  3. Probing NBT SSH TCP ports 22 (permanent) and 31 (HU Tool USB) + SSH banner

Optional --test-login uses paramiko (<4) to verify root login (`uname -a; id`).
Never modifies anything on the car.
"""
import argparse
import getpass
import socket
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
IDENT_PORT = 6811


def detect_enet_source():
    """Return local 169.254.x.x source IP if routed to APIPA, else None."""
    try:
        probe = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        probe.connect(("169.254.1.1", 9))
        ip = probe.getsockname()[0]
        probe.close()
        if ip.startswith("169.254."):
            return ip
    except OSError:
        pass
    return None


def discover_zgw(src, timeout=3.5):
    """Send HSFZ identification broadcast (UDP 6811) -> (gateway_ip, vin) or (None, None)."""
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
    if src:
        try:
            sock.bind((src, 0))
        except OSError:
            pass
    sock.settimeout(timeout)
    try:
        sock.sendto(struct.pack(">IH", 0, 0x0011), ("169.254.255.255", IDENT_PORT))
        data, addr = sock.recvfrom(512)
    except OSError:
        return None, None
    finally:
        sock.close()
    ident = data[6:].decode("latin1", "replace")
    vin = ident.split("BMWVIN", 1)[1][:17] if "BMWVIN" in ident else "UNKNOWN"
    return addr[0], vin


def probe_ssh_port(host, port, src=None, timeout=3.0):
    """Check if TCP port is open and read the SSH server banner."""
    try:
        sock = socket.create_connection(
            (host, port),
            timeout=timeout,
            source_address=(src, 0) if src else None,
        )
    except OSError as exc:
        return False, str(exc)

    banner = ""
    try:
        sock.settimeout(3.0)
        raw = sock.recv(256)
        banner = raw.decode("ascii", "replace").strip().splitlines()[0] if raw else "(no banner)"
    except OSError:
        banner = "(connected, banner read timed out)"
    finally:
        sock.close()
    return True, banner


def test_ssh_login(host, port, user):
    """Attempt authenticated read-only SSH command via paramiko 3.x."""
    try:
        import paramiko
    except ImportError:
        print('  [!] 未安装 paramiko，请先执行: pip3 install "paramiko>=3.4,<4"')
        return False

    ver = getattr(paramiko, "__version__", "")
    if ver.split(".", 1)[0].isdigit() and int(ver.split(".", 1)[0]) >= 4:
        print('  [!] 当前 paramiko 版本为 %s，已移除 ssh-rsa 支持；请降级: pip3 install "paramiko>=3.4,<4"' % ver)
        return False

    pw_file = ROOT / "local" / "password.txt"
    if pw_file.is_file():
        password = pw_file.read_text(encoding="utf-8-sig").splitlines()[0]
        print("  使用 local/password.txt 中的密码测试登录...")
    else:
        password = getpass.getpass("  输入 %s@%s:%d 密码（默认可试 ts&SK412）: " % (user, host, port))

    client = paramiko.SSHClient()
    client.set_missing_host_key_policy(paramiko.AutoAddPolicy())
    try:
        client.connect(
            host,
            port=port,
            username=user,
            password=password,
            look_for_keys=False,
            allow_agent=False,
            timeout=20,
            banner_timeout=60,
            auth_timeout=60,
        )
        _, stdout, stderr = client.exec_command("uname -a; id", timeout=15)
        out = stdout.read().decode("utf-8", "replace").strip()
        err = stderr.read().decode("utf-8", "replace").strip()
        print("  [OK] SSH root 登录成功！")
        if out:
            for line in out.splitlines():
                print("       %s" % line)
        if err:
            print("       stderr: %s" % err)
        return True
    except Exception as exc:
        print("  [FAIL] SSH 登录失败: %s" % exc)
        return False
    finally:
        client.close()


def main():
    ap = argparse.ArgumentParser(description="BMW NBT ENET & SSH preflight checker (read-only)")
    ap.add_argument("--host", default="169.254.199.99", help="NBT IP address (default: 169.254.199.99)")
    ap.add_argument("--port", type=int, help="Specific SSH port to test with --test-login (default: auto 22/31)")
    ap.add_argument("--user", default="root", help="SSH username (default: root)")
    ap.add_argument("--src", help="Local ENET 169.254.x.x source IP (default: auto)")
    ap.add_argument("--timeout", type=float, default=3.0, help="TCP probe timeout seconds (default: 3.0)")
    ap.add_argument("--test-login", action="store_true", help="Also verify SSH login via paramiko 3.x")
    args = ap.parse_args()

    print("=== BMW NBT ENET / SSH 连通自检（只读）===\n")

    src = args.src or detect_enet_source()
    if src:
        print("[1/3] 本机 ENET 网卡地址: %s  [OK]" % src)
    else:
        print("[1/3] 未检测到 169.254.x.x 链路本地地址  [WARN]")
        print("      请确认：ENET 线已插稳、车辆点火开关已打开（ACC/ON）、以太网设为 DHCP 且已关闭 VPN。")

    gw_ip, vin = discover_zgw(src)
    if gw_ip:
        print("[2/3] ZGW 中央网关发现成功: IP=%s, VIN=%s  [OK]" % (gw_ip, vin))
    else:
        print("[2/3] 未收到 ZGW 网关响应 (UDP 6811)  [WARN]")
        print("      若刚接上 ENET 线，请稍等 15-30 秒待网卡获取 169.254.x.x 后重试。")

    print("[3/3] 探测 NBT (%s) SSH 端口..." % args.host)
    ports = [args.port] if args.port else [22, 31]
    open_ports = []
    for p in ports:
        ok, info = probe_ssh_port(args.host, p, src=src, timeout=args.timeout)
        if ok:
            print("      TCP %-2d: 已开放  banner: %s" % (p, info))
            open_ports.append(p)
        else:
            print("      TCP %-2d: 关闭/不可达 (%s)" % (p, info))

    print("\n--- 诊断结论与下一步 ---")
    if not open_ports:
        if gw_ip:
            print("ENET 与车辆网关通信正常，但 NBT 的 SSH 端口（22 / 31）均未开放，说明车机尚未解锁 SSH。")
        else:
            print("未连上 NBT SSH 端口，且未发现 ZGW 网关；请先排查 ENET 物理连接、点火状态与 VPN。")
        print("请按 docs/CN-SSH-UNLOCK.md 选择解锁方案（建议先试方案一 U 盘开端口 31，或方案二/三开端口 22）。")
        return 1

    active_port = args.port if (args.port in open_ports) else open_ports[0]
    if active_port == 22:
        print("NBT 永久 SSH（端口 22）已就绪！")
        print("  测试命令: ssh -o HostKeyAlgorithms=+ssh-rsa -o PubkeyAcceptedAlgorithms=+ssh-rsa %s@%s \"uname -a\"" % (
            args.user, args.host))
        print("  采集探针: python3 scripts/probe_car_telemetry.py --host %s --fetch-hmi-libs" % args.host)
    else:
        print("NBT SSH 端口 %d 已就绪（HU Tool U 盘模式）！" % active_port)
        print("  测试命令: ssh -p %d -o HostKeyAlgorithms=+ssh-rsa -o PubkeyAcceptedAlgorithms=+ssh-rsa %s@%s \"uname -a\"" % (
            active_port, args.user, args.host))
        print("  采集探针: python3 scripts/probe_car_telemetry.py --host %s --port %d --fetch-hmi-libs" % (
            args.host, active_port))
        print("  如需转为永久端口 22（拔掉 U 盘也生效），参见 docs/CN-SSH-UNLOCK.md 第 3 节 sysetshell 步骤。")

    if args.test_login:
        print("\n--- 执行 SSH root 登录验证 ---")
        return 0 if test_ssh_login(args.host, active_port, args.user) else 2

    return 0


if __name__ == "__main__":
    sys.exit(main())
