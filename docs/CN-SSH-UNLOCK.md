# BMW 原厂 NBT 解锁 SSH 完整流程

本文档面向原厂 **BMW NBT（F 系列，iDrive 4，QNX 6.5 x86）** 主机（不适用于 NBT Evo 或 CIC），用于在使用 ENET 线部署本项目前解锁车机 SSH root 权限。

---

## 0. 操作前必读（安全红线）

> [!CAUTION]
> **严禁在 NBT 车机上执行 `/sbin/shutdown`！**
> 无论是通过 SSH、串口还是脚本，执行 `/sbin/shutdown` 会导致 NBT 主机进入 **boot lock（启动死锁）**，只能通过断开车辆 12V 电瓶负极才能恢复。
>
> **正确的重启 NBT 方式（任选其一）：**
> 1. 长按中控音量/电源旋钮约 **30 秒**，直到屏幕黑屏重启；
> 2. 通过 ENET 线向中央网关 ZGW 发送标准诊断复位（`UDS 11 01`）：
>    ```bash
>    python3 scripts/nbt_reset.py
>    ```
> 3. 锁车离开等待车辆彻底休眠（约 15–30 分钟）后重新上电。

其他注意事项：
- 全程保持车辆处于 **点火开关打开（ACC/ON）或怠速供电状态**，防止中途休眠或亏电。
- 不要随意终止或修改原厂核心进程（如 `HmiMain3D`、`io-nme`、`DisplayManager`）。
- 若使用 `sysetshell` 开启永久调试标志 `SYS_DEBUG=0x01`，后续用 ISTA 读码会出现一条“主机未经授权访问”的故障记录，不影响任何车辆功能；如需彻底消除，按后文回退章节改回 `0x00` 并清码即可。

---

## 1. 三种解锁方案对比

| 方案 | 费用 | 是否拆机 | 开放端口 | 持久性 | 适用情况与说明 |
|---|---|---|---|---|---|
| **方案一：U 盘 + HU Tool 2.6（推荐优先尝试）** | 免费 | 免拆机 | **TCP 31**（连上后可按需升级为永久 **22**） | 拔盘重启失效（除非手动改 `SYS_DEBUG=0x01`） | 社区已在 2014 款 F11 原厂 NBT（含较新 I-Level `F010-19-03-509` / `NBT_O16255A`）实测跑通；依赖具体固件版本，不保证 100% 全版本命中 |
| **方案二：FeatureInstaller / flashxcode（ENET 一键）** | 约 \$21 | 免拆机 | **TCP 22** | 永久 | 最省心；需 Windows 电脑 + ENET 线 + 按车架号购买激活码 |
| **方案三：Jacinto 调试串口（硬核兜底）** | 约 ¥15（3.3V TTL 模块） | 需拆机开盖 | **TCP 22** | 永久 | **不挑任何软件/固件版本，100% 可用**，全程离线可控，无第三方远程写入 |

**建议顺序**：先接 ENET 线用 `scripts/check_nbt_ssh.py` 测物理连通性 → 优先尝试 **方案一（免拆机零成本）** → 若本车固件不支持方案一，再视个人偏好选择 **方案二（省心免拆）** 或 **方案三（免费拆机兜底）**。

---

## 2. 准备工作：ENET 线连通自检（解锁前即可做）

拿到 OBD-ENET 线后，先确认电脑到车机的链路与 ZGW 网关通信正常：

1. 将 ENET 线一端插车辆主驾下方 OBD-II 接口，另一端插电脑网口（Mac 需配 USB-C/雷电转千兆以太网转接头）。
2. 打开车辆点火开关（**不踩刹车按一次一键启动**，仪表盘点亮）。
3. 网卡设置：
   - **macOS**：`系统设置 → 网络 → 以太网`，配置 IPv4 设为 **使用 DHCP**（约 10–30 秒后会自动回落获取 `169.254.x.x` 链路本地地址，状态显示“自定分配的 IP”即正常）。测试期间建议暂时关闭 VPN / 代理软件，防止劫持 `169.254.0.0/16` 路由。
   - **Windows**：以太网适配器 IPv4 保持“自动获取 IP 地址”，同样等待获取 `169.254.x.x`；如开有 VPN 或虚拟机桥接网卡，建议先关闭。
4. 在项目根目录运行零依赖自检脚本：
   ```bash
   python3 scripts/check_nbt_ssh.py
   ```
   脚本会依次检查：
   - 本机 ENET 网卡的 `169.254.x.x` 地址；
   - 通过 HSFZ `6811` 广播自动发现 **ZGW 网关 IP 与 17 位 VIN（车架号）**；
   - 探测 NBT 默认地址 `169.254.199.99` 的 **TCP 22** 与 **TCP 31** 端口是否开放。

只要识别出网关 IP 和 VIN，就证明 ENET 线和电脑网络已就绪，可以进入解锁步骤。

---

## 3. 解锁方案详解

### 方案一：免费免拆机 — U 盘 + HU Tool 2.6（开端口 31）

> [!WARNING]
> **工具来源与操作范围提醒**：HU Tool 2.6 在网络上存在多个第三方打包版本，**仅使用其生成 `NBT-SSH` 对应的 `UPD01234.bin` 文件**，切勿在车上随意执行其 FSC、区域转换、V850 清空等高危功能，以免触发防盗保护或损坏车机。

#### 操作步骤
1. **准备 U 盘**：
   - 找一个容量较小（如 4–32 GB）的普通 U 盘。
   - 格式化为 **FAT32**，分区表必须为 **MBR**（不是 GPT，也不是 exFAT/NTFS）。
     - macOS 可在“磁盘工具”中点击左上角“显示 → 显示所有设备”，选中整个 U 盘物理设备 → 抹掉 → 格式选 **MS-DOS (FAT)**，方案选 **主引导记录 (MBR)**。
2. **生成激活文件 `UPD01234.bin`**：
   - 在 Windows 电脑（或虚拟机）运行 HU Tool 2.6（社区常见获取渠道如 `binunlock.com` 等宝马工具站）。
   - 进入 **`Patching → NBT-SSH`**，输入车辆后 7 位或完整 VIN（按工具界面提示），生成 **`UPD01234.bin`**。
   - 将 `UPD01234.bin` 单独复制到 U 盘**根目录**。
3. **插入车机并触发加载**：
   - 将 U 盘插入中央扶手箱原厂 USB 接口。
   - 在 iDrive 中尝试进入 `设置 → 软件更新 → 更新软件`。
   - **关键坑点**：即使屏幕提示 **“操作当前不可用 / Operation currently not available”**，**不要拔掉 U 盘！**
   - **保持 U 盘插在扶手箱 USB 口内**，重启 NBT 主机：
     - 方式 A（快速）：电脑连 ENET 线执行 `python3 scripts/nbt_reset.py`，或长按中控音量旋钮约 30 秒重启主机；
     - 方式 B（完全休眠，若热重启未生效）：保持 U 盘插着，熄火锁车等待整车进入深度休眠（30 分钟以上或隔夜）后重新上电。
4. **检测端口 31**：
   - NBT 启动完成后，插上 ENET 线运行：
     ```bash
     python3 scripts/check_nbt_ssh.py
     ```
   - 若输出显示 **`TCP 31 已开放`** 且回显 `SSH-2.0-OpenSSH_5.2 QNX_Secure_Shell...`，即表示解锁成功。

#### 可选：从端口 31 转为永久端口 22（不再依赖插着 U 盘）
端口 31 激活通常只修改内存/临时状态，拔掉 U 盘重启后会恢复关闭。你有两个选择：
- **不改持久配置（零痕迹）**：保持不改 `SYS_DEBUG`，后续所有脚本都加 `--port 31` 即可（如 `probe_car_telemetry.py --port 31`、`nbt_aa_installer.py --port 31`、`build_all.py --install --port 31`）。装好 CarPlay 后拔掉 U 盘即可正常用车。
- **转为永久端口 22（适合后续频繁调试 GPS/轮速）**：
  1. 先通过端口 31 登录 NBT：
     ```bash
     ssh -p 31 -o HostKeyAlgorithms=+ssh-rsa -o PubkeyAcceptedAlgorithms=+ssh-rsa root@169.254.199.99
     ```
  2. 在车机 shell 中执行（**注意**：从 ENET SSH 登录进去的本身就是 Intel x86 主板，直接运行 `sysetshell` 即可）：
     ```sh
     sysetshell
     connect
     login Diagnose
     getk SYS_DEBUG
     setk SYS_DEBUG=0x01
     getk SYS_DEBUG
     store
     exit
     ```
     确认 `getk SYS_DEBUG` 返回 `1` 后退出。
  3. 拔掉 U 盘，用 `python3 scripts/nbt_reset.py` 重启主机，再运行 `python3 scripts/check_nbt_ssh.py` 验证 **TCP 22** 已常驻开放。

---

### 方案二：付费免拆机 — FeatureInstaller / flashxcode（开端口 22）

如果方案一在你的 NBT 固件版本上未生效，且不想拆机：
1. 准备一台可联网的 Windows 电脑与 ENET 线。
2. 在支持 NBT SSH 解锁的编码服务商（社区实测可用如 `flashxcode.com`，约 \$21）按车架号购买 **NBT SSH Enable** 激活码（`XXXXX-XXXXX` 格式）并下载 **FeatureInstaller**。
3. ENET 线连接 OBD 口、打开点火开关，运行 FeatureInstaller 输入激活码执行解锁。
4. **实测避坑提示**：
   - 有时可能需要**重复尝试 2–3 次**才能成功；
   - **最后一步偶尔会弹出报错提示，但实际上 SSH 已经解锁成功**——不要急着重刷，先运行 `python3 scripts/check_nbt_ssh.py` 或 `ssh` 实测连通性。
5. 另可参考社区 Bimmerfest 经验帖：[Enable SSH (bimmerfest.com/threads/enable-ssh.1495527)](https://www.bimmerfest.com/threads/enable-ssh.1495527/)。

---

### 方案三：免费 100% 兜底 — Jacinto 调试串口（拆机，开端口 22）

不依赖任何软件漏洞或固件版本，仅需一块 **3.3V TTL 电平的 USB 转串口模块**（如 CP2102 / FT232RL / CH340 切换至 3.3V 档，**严禁接 5V**）。详细英文原版见 [docs/SSH-ACCESS-SERIAL.md](SSH-ACCESS-SERIAL.md)。

#### 1. 硬件接线
拆出 NBT 主机并打开上盖，定位 **Jacinto 主板**上的调试排针（引脚位置见仓库图片 [docs/images/nbt-jacinto-debug-serial.png](images/nbt-jacinto-debug-serial.png)）：

| 调试排针引脚 | 主板定义 | 接 USB-TTL 模块 |
|---|---|---|
| Pin 1 | 红箭头起始标记 | 不接 |
| **Pin 3（绿）** | 主板 **RX** | 接模块 **TX** |
| **Pin 4（蓝）** | 主板 **TX** | 接模块 **RX** |
| 外壳螺丝 / GND | 接地 | 接模块 **GND**（可用万用表通断档确认） |

- 串口参数：**`115200` 波特率，8N1，无流控**。
- macOS 可用 `screen /dev/cu.usbserial-* 115200`（Windows 可用 PuTTY / MobaXterm）。

#### 2. 串口命令（开启永久 SSH）
主机上电进入 Jacinto 控制台后，依次输入：
```sh
on -f hu-intel sh
sysetshell
connect
login Diagnose
getk SYS_DEBUG
setk SYS_DEBUG=0x01
getk SYS_DEBUG
store
exit
```
- 第一行 `on -f hu-intel sh` 是从 Jacinto 核切到 Intel x86 主板；
- `getk SYS_DEBUG` 默认返回 `0`，`setk SYS_DEBUG=0x01` 并 `store` 后应返回 `1`；
- 完成后正常断电装回车机，即可通过 ENET 线连接 **TCP 22**。

---

## 4. 解锁后验证、密码与日常 SSH 配置

### 4.1 默认连接参数
- **IP 地址**：`169.254.199.99`（ENET 直连默认地址）
- **端口**：`22`（方案二/三或已改 `SYS_DEBUG=0x01`）或 `31`（方案一临时模式）
- **用户名**：`root`
- **默认 root 密码**：`ts&SK412`（参考社区文档及 `docs/SSH-ACCESS-SERIAL.md`；极少数由第三方特殊刷写过的车机可能是空密码或自定义密码）

### 4.2 macOS / Linux / Windows 命令行测试
NBT 运行的 QNX 6.5 内置 `OpenSSH_5.2`，仅支持旧版 `ssh-rsa` 主机密钥，现代 OpenSSH 必须显式放行：

```bash
# 端口 22（若为方案一端口 31，把 -p 22 改为 -p 31）
ssh -p 22 \
  -o HostKeyAlgorithms=+ssh-rsa \
  -o PubkeyAcceptedAlgorithms=+ssh-rsa \
  -o MACs=+hmac-sha1 \
  root@169.254.199.99 "uname -a; id"
```

成功应看到类似输出：
```text
QNX hu-intel 6.5.0 ... x86pc x86
uid=0(root) gid=0(root)
```

> [!TIP]
> **写入 `~/.ssh/config` 省去每次敲长参数**（仅针对 `169.254.199.99` 生效，不影响其他服务器）：
> ```sshconfig
> Host nbt
>     HostName 169.254.199.99
>     User root
>     Port 22
>     HostKeyAlgorithms +ssh-rsa
>     PubkeyAcceptedAlgorithms +ssh-rsa
>     MACs +hmac-sha1
>     StrictHostKeyChecking no
>     UserKnownHostsFile /dev/null
> ```
> 配置后只需 `ssh nbt`（端口 31 时把 `Port 22` 改为 `Port 31`）。

### 4.3 安装 Python 依赖与保存本机密码
1. 安装 `paramiko` **3.x**（**严禁装 4.x**，4.0 起已移除 `ssh-rsa` 支持）：
   ```bash
   pip3 install "paramiko>=3.4,<4"
   ```
2. 将验证通过的 root 密码写入 `local/password.txt`（已在 `.gitignore` 中，不会被 git 提交）：
   ```bash
   mkdir -p local
   printf 'ts&SK412\n' > local/password.txt
   ```
3. 运行完整登录自检：
   ```bash
   python3 scripts/check_nbt_ssh.py --test-login
   # 若为端口 31，脚本会自动检测并优先使用开放端口，也可手动指定 --port 31
   ```
4. 紧接着进入 [docs/CN-IMPLEMENTATION-HANDOFF.md](CN-IMPLEMENTATION-HANDOFF.md) 的 **阶段 1（只读探测 & 提取 HMI 库）**：
   ```bash
   # 端口 22：
   python3 scripts/probe_car_telemetry.py --fetch-hmi-libs
   # 端口 31：
   python3 scripts/probe_car_telemetry.py --port 31 --fetch-hmi-libs
   ```

---

## 5. 常见坑点与故障排查

| 现象 | 原因 | 解决方法 |
|---|---|---|
| `check_nbt_ssh.py` 未找到 `169.254.x.x` 网卡或找不到网关 | 点火开关未开、网线接触不良、或 VPN 劫持路由 | 确认仪表点亮、关闭 VPN/代理，等待 20–30 秒让网卡拿到 `169.254.x.x` 后重试 |
| `Unable to negotiate with 169.254.199.99: no matching host key type found. Their offer: ssh-rsa` | 现代 OpenSSH 默认禁用了旧 `ssh-rsa` | 命令加上 `-o HostKeyAlgorithms=+ssh-rsa -o PubkeyAcceptedAlgorithms=+ssh-rsa` |
| Python 脚本报 `paramiko 4.x` / 密钥协商失败 | 安装了 `paramiko>=4` | 降级：`pip3 install --force-reinstall "paramiko>=3.4,<4"` |
| `Authentication timeout` 或首次提示密码错误 | NBT 旧版 `sshd` 认证响应偶发较慢（需 20–60 秒） | 本仓库脚本和安装器均已设 `auth_timeout=60`；若首次偶发登录失败，直接重试一次即可 |
| 用 `scp` / `sftp` / `tar -j` 备份车机文件失败 | NBT QNX 默认未启用 SFTP 子系统，且缺少 `libbz2.so.1` | 使用 SSH `exec` 通道 + `cat` 读写（`nbt_aa_installer.py` 与 `probe_car_telemetry.py` 均已采用此方式） |
| 安装 CarPlay 后 iDrive 菜单里看不到入口 | 车辆原厂 FA 选配中可能缺少 **6NR（BMW Apps）**（部分早期低配仅有 6NH） | 用 E-Sys 核对车辆 FA 是否包含 `6NR`（或先查看 `/fs/ram3/nbt-aa-plugin.log` 确认插件是否已被 `HmiMain3D` 加载） |
| 不慎执行了 `/sbin/shutdown` 导致黑屏无法唤醒 | 触发了 NBT boot lock | 断开车辆 12V 电瓶负极等待 1–2 分钟后接回即可恢复 |

---

## 6. 回退：关闭永久 SSH（恢复出厂 `SYS_DEBUG`）

如果后续所有调试和安装都已完成，希望关闭永久 SSH 并消除 ISTA 鉴权故障码：
1. SSH 连入车机执行：
   ```sh
   sysetshell
   connect
   login Diagnose
   setk SYS_DEBUG=0x00
   getk SYS_DEBUG
   store
   exit
   ```
2. 使用 `python3 scripts/nbt_reset.py` 重启 NBT。
3. 用 ISTA 清除一次故障码后，该记录不会再复现。
