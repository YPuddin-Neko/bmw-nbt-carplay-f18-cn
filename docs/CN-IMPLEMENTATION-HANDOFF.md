# BMW NBT CarPlay 中文适配、仪表导航与 GPS/轮速实现及交接文档

本文档记录当前分支在 `valinet/nbt-android-auto` 基础上已完成的**中文适配、全界面汉化、CarPlay 仪表盘导航移植**以及**原车 GPS / 轮速前置准备工作**，供 OBD/ENET 线到位后迁移至新会话继续实车联调与开发。

---

## 1. 仓库与分支状态

- **上游基线**：`https://github.com/valinet/nbt-android-auto.git`（`main` @ `fbab094`）
- **当前开发分支**：`feat/cn-carplay-cluster-gps`
- **适用硬件范围**：原厂 **BMW NBT（F 系列，QNX 6.5 x86）** + **6WA 扩展黑底仪表盘 / 6WB 全液晶仪表盘（无 HUD）**。

---

## 2. 已完成改动清单

### 2.1 iDrive 车机界面全汉化
- **`src/idrive/make_aa_entry_resources.py`**
  - 新增完整简体中文词条字典 `CHINESE`（覆盖状态提示、设置页、高级设置、重启/重置确认、动态 CarPlay/Android Auto 标题与提示）。
  - 为原 XML 中缺少 `textModel` 的 17 个复选框分配独立文本 ID `100..116`（同时补全德语与英语，保留多语言切换能力）。
  - 在 `NbtAndroidAuto_ALL_Texts.zip` 中以 UTF-8 打包以下中文语言包，覆盖不同区域固件可能请求的命名：`zh.txt`、`zh-CN.txt`、`zh-TW.txt`、`zh-HK.txt`、`zh-Hans.txt`、`zh-Hant.txt`、`zh_CN.txt`。
- **`src/idrive/NbtAndroidAuto.xml`**
  - 新增全局唯一 `textIdModel` `900..916`（原最大 ID 为 `849`，全文件共 628 个唯一 ID，无冲突），绑定全部 17 个复选框。
  - 将 XML 内联 `text="..."` 回退文案同步汉化，确保即使语言包未命中也能显示简体中文。

### 2.2 桌面安装器汉化
- **`installer/nbt_aa_installer.py`**
  - 将语言逻辑从二选一（德/英）升级为三语（中/英/德），自动识别 macOS / Windows / Linux 中文环境，并新增 `--lang zh|en|de` 命令行参数。
  - 完整汉化窗口标题、表单标签、按钮、弹窗确认、网关搜索提示及 SSH 常见错误提示。

### 2.3 CarPlay 仪表盘导航投放（无 HUD，面向 6WB / KOMBI）
- **`src/carplay/cp_iap2.c`**
  - 在 `IdentificationInformation (0x1D01)` 中补齐 `0x5204`（`RouteGuidanceLaneGuidanceInformation`）以及 `RouteGuidanceDisplayComponent`（Group 30）的车道引导容量参数 `7` / `8`（`l->basic` 降级路径自动回退，避免兼容风险）。
  - 补充 `CurrentLanguage` / `SupportedLanguage` 默认声明 `"zh"` + `"en"`（可通过 `NBT_CP_LANG` 覆盖，`l->basic` 回退 `"en"`）。
  - 移植上游 `JayJay3071/nbt-android-auto` 的 CarPlay 导航解析逻辑，适配 `valinet` 多链路结构（支持有线 `IAP2_WIRED` 与无线 `IAP2_TUNNEL`，使用 `g_rg_mx` 互斥保护）：
    - `0x5201`（`RouteGuidanceUpdate`）：引导状态（含状态 1 与状态 6）、剩余距离、单位、当前/下个路口索引、车道索引与开关。
    - `0x5202`（`RouteGuidanceManeuverUpdate`）：转向类型映射、环岛出口角度、其他岔口角度 `exits=`、路名。
    - `0x5204`（`RouteGuidanceLaneGuidanceInformation`）：车道箭头与推荐车道。
  - 统一写入 `/fs/ram3/nbt-aa-native/nav.state`，引导期间每 5 秒刷新保活（防等红灯静止时仪表消失），会话结束自动清理。
- **`src/android_auto/nbt_native_service.c`**
  - CarPlay 进程结束时补充清理 `/fs/ram3/nbt-aa-native/nav.state`。
- **`src/android_auto/knob/nbt_cluster.cpp`**
  - 同步上游环岛岔口短线（`exits=`）绘制逻辑。

### 2.4 仪表盘中文编码与列表汉化
- **`src/android_auto/knob/cluster_text.hpp`** & **`src/android_auto/knob/nbt_cluster.cpp`**
  - 解决原 `nbt_cluster` 强转单字节 `ISO-8859-15` 导致中文路名显示 `????` 的问题。
  - 纯拉丁字符保持原 `0x01`（ISO-8859-15）不变；含中文/Unicode 时自动按配置编码输出：
    - 默认 `utf16-0`（编码字节 `0x00` + UTF-16BE + `00 00`，与 MOST 规范及已实车验证的 FBlock CA 一致）。
    - 支持通过环境变量 `NBT_CLUSTER_CJK` 或车机文件 `/var/opt/hmi/data/rw/NbtAndroidAutoRT/cluster.cjk` 切换：`utf16-0` / `utf8-2` / `utf16-2` / `utf16le-0` / `iso`。
  - 重写 `fitStreet()` 为 UTF-8 感知、按视觉列宽截断（中文按 2 列、ASCII 按 1 列，默认 16 列 ≈ 8 个汉字，可通过 `NBT_CLUSTER_STREET_COLS` 调整），避免截断半个多字节汉字。
  - 新增实车编码探测命令：`./nbt_cluster --text-test "中环路高架"`，依次轮播 4 种编码（每种 4 秒，并在距离栏显示 1/2/3/4 编号），15 秒内肉眼锁定本车仪表最佳编码。
- **`src/android_auto/knob/nbt_knob.cpp`**（仪表盘 FBlock `CA` 电话/通话/切歌/浮层菜单）
  - 底层 `kombi_list.hpp` 已使用 UTF-16BE，将 `kl::` 命名空间全部交互文案汉化（重拨、打开电话、接听、拒接、挂断、正在拨号、通话已结束、开始测算均速、行程信息、车辆状态、隐藏浮层、大号浮层、备选位置开/关）。设置 `NBT_CLUSTER_LANG=en` 可切回英文。

### 2.5 画面悬浮 OSD（行车电脑 + 音量条）汉化
- **`scripts/gen_panel_font_cjk.py`** & **`src/android_auto/decoder/nbt_panel_font_cjk.h`**
  - 不改动原 `nbt_panel_font.h`，独立生成 14 个中等字重中文字模（`行车电脑辆程娱乐电话音量导航静音`，20 px / 行高 27 px，仅占 7,560 字节）。
- **`src/android_auto/decoder/nbt_decoder.c`**
  - 实现 UTF-8 解码与字模查表 `panel_next_glyph()`（保留原 `0xB0` 度数符号与 `1..12` 图标兼容），汉化浮层标题（`行车电脑` / `行程` / `车辆`）与音量弹窗名称（`娱乐` / `电话` / `音量`）。设置 `NBT_OSD_LANG=en` 可切回英文。

### 2.6 原车 GPS + 轮速前置骨架（默认关闭，零侵入）
- **`src/carplay/cp_locshm.h`**：定义车机遥测共享内存契约 `/dev/shmem/nbt-car-loc`（seqlock 无锁读写，含 GNSS 经纬度/海拔/航向/卫星/HDOP、车速与四轮轮速数组、档位 `P/R/N/D`、可选陀螺仪三轴角速度）以及纯文本测试回退文件 `/fs/ram3/nbt-car-loc`。
- **`src/carplay/cp_loc.h` & `src/carplay/cp_loc.c`**：
  - 实现标准 NMEA-0183 `$GPGGA`、`$GPRMC` 与 Apple CarPlay `$PASCD`（轮速+档位）格式化器及 XOR 校验和。
  - 实现 `0xFFFA`（`StartLocationInformation`）请求参数解析（兼容带/不带 ComponentIdentifier 两种布局）。
  - 实现 `/dev/shmem/nbt-car-loc` 与 `/fs/ram3/nbt-car-loc` 读取。
  - 开关控制：`loc_enabled()` 仅当 `/var/opt/hmi/data/rw/NbtAndroidAutoRT/carplay.loc` 存在或 `NBT_CP_LOC=1` 时生效，默认关闭。
- **`src/carplay/cp_iap2.c` & `scripts/build_qnx.py`**：
  - 启用 `carplay.loc` 后，自动在 `0x1D01` 声明 `LocationInformationComponent`（Group 22：GPGGA/GPRMC/PASCD）及 `0xFFFA`/`0xFFFB`/`0xFFFC`，处理启停请求并在主循环中按 1 Hz 推 GNSS、5 Hz 推 `$PASCD`（`l->basic` 自动降级不声明）。
  - `build_qnx.py` 已将 `cp_loc` 加入 `nbt_carplay` 编译列表。
- **`src/idrive/aa_entry_plugin.cpp`**：
  - 启用 `carplay.loc` 时，自动向 `HmiMain3D` 额外订阅 CDS `navigation.GPSPosition` 与 `navigation.GPSExtendedInfo`，记录首次原始 JSON 到 `/fs/ram3/nbt-aa-plugin.log` 并写入 `/fs/ram3/nbt-car-gps`（为路线 A 做好前置）。
- **`scripts/probe_car_telemetry.py`**：
  - 一键只读 SSH 探测脚本，用于 OBD/ENET 线到位后采集车机全部关键信息并拉取链接插件所需的两个原厂库（支持 `--port 22/31`）。
- **`docs/CN-SSH-UNLOCK.md`、`AGENTS.md` & `scripts/check_nbt_ssh.py`**：
  - 完整中文 NBT SSH 解锁流程（覆盖免费 U 盘端口 31、FeatureInstaller/flashxcode、拆机 Jacinto 串口三种方案，以及严禁 `/sbin/shutdown` 的安全红线）。
  - 零依赖 ENET / ZGW 网关 / VIN / TCP 22 & 31 端口连通自检脚本 `scripts/check_nbt_ssh.py`，同时为 `scripts/build_all.py` 补全 `--port` 参数以兼容端口 31。

---

## 3. 已执行的主机测试验证

已在 macOS 本机使用 `cc` / `g++` / `python3` 执行以下测试并全部通过：

| 测试项 | 命令 | 结果 |
|---|---|---|
| GPS / 轮速 NMEA & `$PASCD` & `0xFFFA` 单测 | `cc -std=gnu99 -Wall -Wextra -Isrc/carplay src/carplay/cp_loc.c src/carplay/test_loc_host.c -lm -o /tmp/tloc && /tmp/tloc` | **14 / 14 通过** |
| 仪表盘 CJK 编码与截断单测 | `g++ -std=c++11 -Wall -Wextra -Isrc/android_auto/knob src/android_auto/knob/test_cluster_text_host.cpp -o /tmp/tct && /tmp/tct` | **10 / 10 通过** |
| 仪表盘列表 FBlock CA（含中文 UTF-16BE） | `g++ -std=c++11 -Wall -Wextra -Isrc/android_auto/knob src/android_auto/knob/test_kombi_list_host.cpp -o /tmp/tkl && /tmp/tkl` | **19 / 19 通过** |
| CarPlay 既有主机单测回归（`callplan` / `bplist`） | `test_callplan_host.c`、`test_bplist_host.c` | **全部通过（72 + 8 项）** |
| OSD 中文字模头文件编译与字符覆盖检查 | 编译验证 `nbt_panel_font_cjk.h` 覆盖 6 个中文标题 | **14/14 字模通过** |
| `cp_iap2.c` 与全部 Python 脚本语法检查 | `cc -fsyntax-only`、`py_compile`、`make_aa_entry_resources.py` | **零警告通过** |

**尚未执行的验证（待 OBD/ENET 线到位与 QNX 编译环境就绪后进行）**：
1. QNX 6.5 x86 交叉编译全量构建（需要 QNX SDP 6.5 工具链 + 车机提取的 `libAppFramework.A.so` / `libCoreFramework.A.so`）。
2. 实车验证 iDrive 中文菜单、6WB 仪表中文编码字节、CarPlay 导航实车投仪表、以及原车 GPS/轮速数据源对接。

---

## 4. OBD / ENET 线到位后的实施路线（Runbook）

### 阶段 0：解锁并连通车机 SSH
> **安全红线**（详见 [AGENTS.md](../AGENTS.md) 与 [docs/CN-SSH-UNLOCK.md](CN-SSH-UNLOCK.md)）：**严禁在 NBT 上执行 `/sbin/shutdown`**（会触发 boot lock，只能断 12V 电瓶恢复）；重启主机一律使用 `python3 scripts/nbt_reset.py` 或长按音量旋钮约 30 秒。

1. ENET 线连接电脑与车机 OBD 口，打开点火开关（ACC/ON），运行零依赖自检脚本确认网卡 `169.254.x.x`、ZGW 网关 IP、VIN 及当前 SSH 端口状态：
   ```bash
   python3 scripts/check_nbt_ssh.py
   ```
2. 按 [docs/CN-SSH-UNLOCK.md](CN-SSH-UNLOCK.md) 完成 NBT SSH 解锁：
   - **优先免拆机免费试**：U 盘（FAT32+MBR）放 HU Tool 2.6 生成的 `UPD01234.bin` → 插扶手箱 USB 口不拔盘重启/休眠 → 开放 **TCP 31**（连上后可按需用 `sysetshell` 开启永久端口 22）。
   - **免拆机付费**：FeatureInstaller / flashxcode（约 \$21）开放 **TCP 22**。
   - **免费 100% 兜底**：拆机接 3.3V TTL 到 Jacinto 调试串口（[docs/SSH-ACCESS-SERIAL.md](SSH-ACCESS-SERIAL.md)）开放 **TCP 22**。
3. 解锁后验证登录（如使用端口 31，把 `-p 22` 改为 `-p 31`，后续所有脚本同样加 `--port 31`）：
   ```bash
   ssh -p 22 -o HostKeyAlgorithms=+ssh-rsa -o PubkeyAcceptedAlgorithms=+ssh-rsa root@169.254.199.99 "uname -a; id"
   ```
4. 将 root 密码（默认 `ts&SK412`）写入 `local/password.txt`（已在 `.gitignore` 中，勿提交），并安装 `paramiko` 3.x：
   ```bash
   pip3 install "paramiko>=3.4,<4"
   python3 scripts/check_nbt_ssh.py --test-login
   ```

### 阶段 1：运行只读探测 & 提取 HMI 库（必做第一步）
```bash
# 端口 22：
python3 scripts/probe_car_telemetry.py --host 169.254.199.99 --fetch-hmi-libs
# 若为 U 盘临时解锁的端口 31：
python3 scripts/probe_car_telemetry.py --host 169.254.199.99 --port 31 --fetch-hmi-libs
```
执行后会在 `local/car-probe/` 生成 7 份只读报告，并把 `libAppFramework.A.so` 与 `libCoreFramework.A.so` 保存到 `local/hmi-libs/`。重点核对：
- **`02_plugins_and_lang.txt`**：看原厂插件 `*_Texts.zip` 里中文文件名是什么（如 `zh-CN.txt` 或 `zh_CN.txt`），确认已被 `make_aa_entry_resources.py` 覆盖。
- **`05_cds_properties.txt`**：看 `HmiMain3D` 支持的全部 `navigation.*` / `driving.*` / `sensors.*` CDS 属性名（确认路线 A 可用字段）。
- **`03_processes_and_dev.txt` + `04_dsi_services.txt` + `06_nav_binaries_and_libs.txt`**：看 NBT QNX 底层是否存在原始 GNSS 串口/设备节点、以及原厂导航/定位的 DSI 服务名（决定是否升级路线 B 获取高频四轮轮速与原始 GNSS）。

### 阶段 2：编译部署并验证汉化与 CarPlay 仪表导航
1. **编译环境准备**（二选一）：
   - **方案 1（官方路径）**：在 Windows 电脑或 Windows 虚拟机中按 `docs/DEVELOPMENT.md` 配置 QNX SDP 6.5.0（`C:\QNX650` + 授权 + `local/hmi-libs/` + `local/pem/`），运行 `python scripts/build_all.py` 生成安装包。
   - **方案 2（GitHub Actions / 开源工具链）**：参考上游 PR `valinet#2`（`mbalous/nbt-android-auto`）配置 Linux/CI 交叉构建，或在个人私有仓库上传 `local.7z` 触发 CI 自动编译。
2. **安装部署**：
   ```bash
   python3 installer/nbt_aa_installer.py --lang zh
   ```
   安装完成后重启 iDrive。
3. **验证 6WB 仪表中文编码（15 秒锁定）**：
   先停掉后台 `nbt_cluster`，执行编码轮播测试：
   ```bash
   ssh -o HostKeyAlgorithms=+ssh-rsa root@169.254.199.99 \
     "slay nbt_cluster; LD_LIBRARY_PATH=/opt/sys/lib:/lib:/usr/lib /fs/ram3/nbt-aa-native/nbt_cluster --text-test '中环路高架'"
   ```
   观察 6WB 仪表上方路名栏和距离栏数字 `1 / 2 / 3 / 4`：
   - `1` 正常显示中文 → `utf16-0`（已是默认，无需配置）
   - `2` 正常 → `echo utf8-2 > /var/opt/hmi/data/rw/NbtAndroidAutoRT/cluster.cjk`
   - `3` 正常 → `echo utf16-2 > /var/opt/hmi/data/rw/NbtAndroidAutoRT/cluster.cjk`
   - `4` 正常 → `echo utf16le-0 > /var/opt/hmi/data/rw/NbtAndroidAutoRT/cluster.cjk`
4. **验证 CarPlay 导航投仪表**：
   重新拉起服务，连接 iPhone，在高德 / 百度 / 苹果地图发起导航，观察 6WB 仪表是否显示大箭头、距离条、车道线、中文路名；检查日志：
   ```bash
   cat /fs/ram3/nbt-aa-native/nav.state
   tail -n 50 /fs/ram3/nbt-cluster.log
   grep -iE "route guidance|manoeuvre|5201|5202|5204" /fs/ram3/nbt-aa-native/carplay-*.log
   ```

### 阶段 3：实现并实车联调原车 GPS + 轮速

#### Step 3.1 静态闭环验证（先验证 iPhone 接受 `0xFFFB` 与 `$GPGGA`/`$GPRMC`/`$PASCD`）
在车机启用 `carplay.loc` 并写入一组静态测试坐标与车速，验证 iPhone 识别外部定位与 `$PASCD`：
```bash
# 1. 开启 LocationInformation 开关并重启服务
touch /var/opt/hmi/data/rw/NbtAndroidAutoRT/carplay.loc
# 2. 写入静态测试样本（上海人民广场 + 36 km/h = 10 m/s + D 档）
cat > /fs/ram3/nbt-car-loc << 'EOF'
lat=31.2304
lon=121.4737
alt=12.5
heading=90.0
gps_speed=10.0
speed=10.0
gear=D
sats=10
hdop=0.9
fix=1
EOF
# 3. 连接 CarPlay 后检查日志：
grep -iE "LocationInformation|FFFA|fffb|1d03" /fs/ram3/nbt-aa-native/carplay-*.log
```
重点确认：
1. `0x1D01`（带 Group 22）被 iPhone `0x1D02` 接受（没有触发 `0x1D03` 拒绝）。
2. iPhone 发来 `0xFFFA`（`StartLocationInformation`）并日志打印 `mask 0x...`。
3. 手机地图定位跳到测试坐标（或移动车速时地图平滑推进）。

#### Step 3.2 对接真实车机数据源（根据阶段 1 探针结果选路线）

| 路线 | 数据来源 | 优点 | 局限 | 需补写的模块 |
|---|---|---|---|---|
| **路线 A（推荐先跑通）** | `aa_entry_plugin.cpp` 的 CDS：`navigation.GPSPosition`、`navigation.GPSExtendedInfo`、`driving.speedActual`、`driving.gear` | 已在 `aa_entry_plugin.cpp` 埋好订阅钩子，零底层风险，1 天内可实车跑通 | GPS 约 1 Hz（已融合地图匹配），车速约 1–5 Hz（非原始四轮独立脉冲） | 解析 `05_cds_properties.txt` + `nbt-aa-plugin.log` 首次 JSON 格式，写一个轻量解析器将 `/fs/ram3/nbt-car-gps` + `/fs/ram3/nbt-aa-trip` + `driving.gear` 写入 `/dev/shmem/nbt-car-loc`（可直接放在 `aa_entry_plugin.cpp` 或 `nbt_knob.cpp`） |
| **路线 B（高精度进阶）** | NBT QNX 底层 GNSS 通道 + 原厂定位/传感器 DSI（`NavDR` / 轮速脉冲 / 陀螺仪） | 10 Hz 真实轮速脉冲 + 原始 GNSS + 可选陀螺仪 `$PAGCD`，隧道惯导体验最接近原厂 CarPlay | 需基于 `local/car-probe/03,04,06` 定位具体 DSI 接口或二进制符号 | 新增独立守护进程 `nbt_locd` 订阅底层 DSI / 设备节点，按 10 Hz 写入**同一个** `/dev/shmem/nbt-car-loc`（`cp_loc.c` 与 `cp_iap2.c` 消费端零改动，只需按需扩展 `$PASCD` 多样本批量缓冲和 `$PAGCD`） |

---

## 5. 实车验证结果（2015 华晨宝马 F18 LCI NBT + 6WA 仪表）

以下功能均已在实车上完成 QNX 6.5 x86 交叉编译、刷入与验证：

| 项目 | 实车验证结论 | 关键实现细节 |
|---|---|---|
| **iDrive 全中文界面与设置开关** | 已验证通过 | 覆盖全部主界面、高级设置、弹窗文案；高级设置新增 **`仪表盘导航显示`** 实时开关（`cluster.off`，默认开启，250 ms 内生效无需重启） |
| **硬件 H.264 解码与倒车切换** | 已验证通过 | 车机硬件解码 `0.5 ms/帧`、0 报错；倒车档位（`driving.gear == 2`）与 PDC（`sensors.PDCStatus == 1/3`）自动隐藏 CarPlay 并切回原厂倒车影像 |
| **有线 CarPlay 宽屏缩放 / 供电 / 麦克风** | 已验证通过 | `carplay.compact`（`305×114 mm`）、`carplay.ma` 默认 `800 mA`、现代宝马原厂图标（`carplay.oem-icon.png`）、原车顶棚麦克风经 `natp` 回声消除用于通话与 Siri |
| **方向盘最近通话（`0x4170`/`0x4171`）** | 已验证通过 | 与 GPS 握手解耦，不再因 GPS 参数回退被误关，方向盘电话按键正常列出最近通话 |
| **原车 GPS + 车速 / 档位（`0xFFFA`/`0xFFFB`）** | 已验证通过 | 读取 `/dev/nav/gps`（u-blox UBX）+ `/fs/ram3/nbt-aa-trip` + `/fs/ram3/nbt-aa-gear` 输出 `$GPGGA`/`$GPRMC`/`$PASCD`；iAP2 `0x1D01` 仅在 param 6/7 声明 `0xFFFA`/`0xFFFB`/`0xFFFC`（不发 Group 22），10 ms 零重试直连并通过 5 Hz 实车推流验证 |
| **6WA 仪表盘中文导航与昼夜主题色箭头** | 已验证通过 | 适配 6WA `HUDTerminal (0x82)` 实例：`0x01` 主区、`0x02` 路名、`0x03` 距离、`0x04` 单位、`0x07/0x08` 箭头画布（`176×126`）、`0x16` 距离进度条；全部 6WA 文本强制 `0x00` + UTF-16BE（修复单字节 `"m"` 误解码为 `洀`）；按实车中国版原厂导航 `apnnavc` 协议主动下发 `0x218=0x03(op=0)`（线色）、`0x219=0x04`（线宽）、`0x21C=0x03`（填充模式，冷启动必需）、`0x21B=0x03`（昼白夜橙主题填充色）与 `0x20E`（切换可见性），以顺时针 4 点凸多边形垂直居中对齐进度条（`y=45..113`），并监听开机 `0x200`/`0x22B` 自动重绘 |

### 实车当前持久化配置（`/var/opt/hmi/data/rw/NbtAndroidAutoRT/`）
- `cluster.layout` = `6wa`（开机直接锁定 6WA 布局）
- `carplay.loc` = 开启（原车 GPS + 车速/档位）
- `carplay.compact` = 开启（`305×114 mm` 宽屏缩放）
- `carplay.oem-icon.png` = 现代宝马返回图标
- `cluster.off` = 不存在（默认开启仪表盘导航，可通过高级设置 `仪表盘导航显示` 随时开关）
- `decoder.sw` = 不存在（默认硬件 H.264 解码）
