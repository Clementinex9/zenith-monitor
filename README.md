<div align="center">

<img src="assets/icon.svg" width="96" height="96" alt="Zenith Monitor Icon" />

# Zenith Monitor

**面向 Ubuntu / Linux 桌面的原生 C++20 实时性能与电池电源监测仪表盘**

[![Language](https://img.shields.io/badge/C%2B%2B-20-00599C?style=flat-square&logo=cplusplus)](https://isocpp.org/)
[![Framework](https://img.shields.io/badge/Qt-6-41CD52?style=flat-square&logo=qt)](https://www.qt.io/)
[![Platform](https://img.shields.io/badge/Ubuntu-24.04%20%2F%2026.04-E95420?style=flat-square&logo=ubuntu)](https://ubuntu.com/)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue?style=flat-square)](LICENSE)

采用 Apple（macOS Sonoma / Sequoia）设计语言打造，全只读采样、原生低开销，集成 CPU / GPU / 内存 / 网络 / 电池健康与外设电量 / 活跃进程、悬浮 HUD 与 GNOME Shell 顶栏扩展。

</div>

---

## ✨ 界面预览

### 1. 概览仪表盘（浅色 / 深色外观实时跟随）

<p align="center">
  <img src="docs/images/overview_light.png" width="49%" alt="Zenith Monitor 概览浅色模式" />
  <img src="docs/images/overview_dark.png" width="49%" alt="Zenith Monitor 概览深色模式" />
</p>

- **统一标题栏**：macOS 交通灯按钮（失焦自动去饱和、悬停呈现符号）、滑动分段导航胶囊（**概览 / 电池与电源 / 活跃进程**）、实时电量微标、浅色/深色/跟随系统一键切换及等宽时钟。
- **分层通透卡片**：16px 连续圆角、顶部 1px 高光边缘、柔和环境阴影与自适应响应式 Bento 网格（3 列 / 2 列 / 1 列）。
- **交互式图表**：60 秒平滑 Catmull-Rom 曲线与渐变面积填充，支持**鼠标悬停十字准星与精确数值浮窗**。

---

### 2. 电池与电源详情（全只读硬件与外设电量）

<p align="center">
  <img src="docs/images/battery_light.png" width="49%" alt="电池与电源浅色模式" />
  <img src="docs/images/battery_dark.png" width="49%" alt="电池与电源深色模式" />
</p>

- **主电池状态与预估**：实时电量胶囊进度条、充放电状态、预估充满 / 剩余可用时间、实时输入/输出功率（`+W` / `-W`）及 ACPI 性能档位（`low-power` / `balanced` / `performance`）。
- **充电与电源档位控制**：支持在界面内直接切换 **充电档位（快充 / 标准 / 养护模式）**、**性能档位（低电量 / 平衡 / 高性能）** 与 **关机 USB 供电**开关（性能档位与养护模式走 UPower 免密直切，快充与 USB 供电支持直写或自动弹出系统 `pkexec` 授权框，切换后毫秒级刷新）。
- **近 5 分钟功耗曲线**：动态功率刻度与最低 / 均值 / 峰值统计。
- **电池健康与策略**：最大容量健康圆环（满充容量 vs 设计容量 Wh）、循环计数、充电策略（快充 / 标准 / 养护模式）及电池养护阈值状态。
- **电气参数与外设电池**：实时电压 / 标称电压、电流、电芯与制造商信息；通过 `UPower` D-Bus 自动识别蓝牙鼠标、键盘、耳机等无线外设电量。

---

### 3. 活跃进程 & 顶部悬浮 HUD

<p align="center">
  <img src="docs/images/processes_light.png" width="60%" alt="活跃进程浅色模式" />
  <img src="docs/images/hud_light.png" width="38%" alt="顶部悬浮 HUD 浅色模式" />
</p>

<details>
<summary>点击展开深色模式截图（活跃进程 & 悬浮 HUD）</summary>

<p align="center">
  <img src="docs/images/processes_dark.png" width="60%" alt="活跃进程深色模式" />
  <img src="docs/images/hud_dark.png" width="38%" alt="顶部悬浮 HUD 深色模式" />
</p>

</details>

- **活跃进程**：支持按进程名或 PID 实时搜索，支持按 **CPU / 内存 / PID** 排序，高占用进程自动高亮提示。
- **顶部悬浮 HUD & GNOME 顶栏扩展**：无顶栏扩展桌面下提供磨砂胶囊悬浮 HUD（悬停平滑展开详情）与系统托盘图标；启用配套 GNOME Shell 扩展时二者自动隐藏，避免重复显示。

---

## ⚡ 核心特性与技术架构

```text
采样线程（1 Hz，全只读，无需 root）
  ├─ /proc/{stat,meminfo,loadavg,uptime,net,pid/stat} ── CPU / 内存 / 交换空间 / 网络 / 进程
  ├─ /sys/class/hwmon & cpufreq ──────────────────────── CPU 温度与主频
  ├─ dlopen("libnvidia-ml.so.1") / nvidia-smi / DRM ──── NVIDIA / AMD / Intel GPU + pci.ids 名称解析
  └─ /sys/class/power_supply + UPower D-Bus ──────────── 电池健康、功率、循环次数与蓝牙外设电量
          │
          ├─ Qt 6 原生仪表盘（DashboardWindow）
          ├─ 顶部悬浮 HUD + 系统托盘（TrayController）
          └─ $XDG_RUNTIME_DIR/zenith-monitor/snapshot.json
                    └─ GNOME Shell 顶栏扩展（只读，1 Hz）
```

| 特性 | 说明 |
|---|---|
| **原生 C++20** | 替代 Python / PySide6 运行时，驻留内存与后台 CPU 开销显著降低 |
| **多平台 GPU 降级** | 优先 `dlopen` NVML，其次限时 `nvidia-smi` 与 DRM sysfs（AMD / Intel），不支持字段显示 `--` |
| **Apple 排版与色彩** | 优先 `Inter Display` / `Inter` + OpenType 等宽数字（`tnum`），高负载（85% / 95%）与低电量（20% / 10%）语义变色 |
| **Wayland / X11 原生体验** | 无边框圆角窗口支持边缘拖拽缩放与标题栏拖动 |

---

## 🛠️ 编译与运行

### 依赖安装（Ubuntu 24.04 / 26.04）

```bash
sudo apt update
sudo apt install -y qt6-base-dev cmake ninja-build g++
```

### 编译与单元测试

```bash
git clone https://github.com/Clementinex9/zenith-monitor.git
cd zenith-monitor

cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build

# 运行单元测试
QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure

# 启动应用
./build/zenith-monitor
```

---

## 📦 安装与打包

### 用户级安装（无需 `sudo`，含自启与 GNOME 顶栏扩展）

```bash
chmod +x scripts/*.sh
./scripts/install.sh
```

> 若新安装了 GNOME 顶栏扩展，注销并重新登录后执行 `gnome-extensions enable zenith-monitor@local` 即可启用。

卸载用户级安装：

```bash
./scripts/uninstall.sh
```

### （可选）配置免密快速充电切换

默认情况下，性能档位与养护模式通过 UPower D-Bus 免密直切；切换「快充 (`Fast`)」或「关机 USB 供电」时会在需要时弹出系统 `pkexec` 授权窗口。如需完全免弹窗直切，可运行一次 udev 授权脚本：

```bash
sudo ./scripts/enable-power-control.sh
# 如需恢复默认 root 权限：
sudo ./scripts/disable-power-control.sh
```

### 构建 `.deb` 安装包

```bash
./scripts/build-deb.sh
sudo apt install ./dist/zenith-monitor_1.1.0-1_amd64.deb
```

---

## ⌨️ 常用命令行参数

| 命令 | 作用 |
|---|---|
| `zenith-monitor` | 启动或唤起完整监控窗口 |
| `zenith-monitor --background` | 后台静默启动（仅展示 GNOME 顶栏扩展或顶部 HUD / 托盘） |
| `zenith-monitor --snapshot` | 采样一次并输出完整 JSON 指标后退出 |
| `zenith-monitor --snapshot --compact` | 输出顶栏扩展使用的精简 JSON（含电池字段） |
| `zenith-monitor --quit` | 通知正在运行的后台实例退出 |

快捷键：`Ctrl+1` / `Ctrl+2` / `Ctrl+3` 切换页面，`Ctrl+W` 收起至后台，`Ctrl+Q` 退出程序。

---

## 📄 许可证

本项目基于 [MIT License](LICENSE) 开源。界面视觉资产与矢量图标均为原创，不包含任何受限字体或商标图形。
