# ADB Socket Hide

面向 Android arm64 的实验性、按 UID 生效的 ADB 可见性控制模块。
以 Magisk 格式打包，可通过 KernelSU 安装，不依赖 SUSFS，不反复写入全局系统属性。

> 实验软件：早期 v0.1.0 曾触发 kernel panic。修正后的 v0.1.2 在一台设备上完成运行测试；
> v0.2.0 已在同一设备临时加载，验证 UID 热更新与文件监听；尚未验证新版开机自动加载。
> 请勿将检测通过视为系统安全、长期稳定或无法被检测的保证。

## 原理

- 接管相关系统调用入口，再根据调用者 UID 决定是否处理；非目标 UID 使用原调用路径。
- 隐藏目标 UID 对 `/dev/socket/adbd` 的查询、打开、连接和目录项，并对 `@jdwp-control` 返回 `ECONNREFUSED`。
- 动态归属目标应用的隔离进程，不波及无关应用的 WebView 等隔离沙箱：
  - AppZygote 隔离进程（`90000–98999`）在 `setresuid` 从目标 UID 切换时直接归属，继承完整隐藏（含属性副本）。
  - 常规隔离进程（`99000–99999`）在加载目标应用的 `.apk`/`.odex`/`.vdex`/`.so` 时按包名精准归属，仅隐藏套接字与路径以避免多线程下属性不一致；`reload.sh`／`load.sh` 自动从 `/data/system/packages.list` 同步 `target_pkgs`。
- 创建只读属性副本，处理 ADB 相关属性及目标应用从 Zygote 继承的映射。
- 系统、root、shell 保持真实 ADB 状态。设置接口和 USB 广播仍需现有 HMA／DuckUSB 框架功能。

入口接管是内核级全局修改；按 UID 筛选并不构成故障隔离。实现缺陷仍可能影响整机。

## 兼容范围与验证

目前只针对以下设备环境准备了构建：

- Redmi M098FE，Android 17，arm64。
- 内核：`6.12.69-android16-6-g0a1dc0413ec7-ab16271006-4k`。
- KernelSU；安装器兼容 Magisk 格式，但没有单独的 Magisk 环境测试。

加载脚本会检查完整内核版本，不匹配则拒绝加载。

| 版本 | 已完成的验证 |
|---|---|
| v0.1.0 | 运行测试出现文件读计数异常和 kernel panic，已撤回 |
| v0.1.2 | ADB Runtime 矛盾数 0、属性来源不一致数 0、faccessat/fchownat 时序异常 0/10000；进程派生和属性读取循环通过 |
| v0.1.3–v0.1.4 | 移除内核默认 UID，改为独立文本配置 |
| v0.2.0 | 内核作用域增删、原子文件替换、非法输入保留旧值、空列表清空和并发更新测试通过；无重启 |
| v0.2.1-hot | 增加隔离进程精准动态归属（AppZygote `setresuid` + 常规隔离进程 APK 路径归属）、修复 `connect` 套接字类型与无 NUL 路径边界；完成单测、本机 43 项 BTF ABI 与 69/69 符号校验，待重启实机加载验证 |

v0.1.2 测试期间真实 adbd 进程没有重启，系统侧属性仍是 `running`／`adb`。
没有进行外部电脑 USB 连接测试，也没有长期稳定性和重启自动加载验证。
原始设备日志与个人检测报告不包含在此仓库中。

## 安装和 UID 配置

从 [Releases](https://github.com/frisk1127/adb-socket-hide/releases) 下载预发布 ZIP。
检查设备内核版本后，通过 KernelSU／Magisk 模块管理器安装。

作用域只读取一个独立文件：

```text
/data/adb/modules/adb_socket_hide/uids.txt
```

每行一个应用 UID，支持空行和 `#` 注释。例如：

```text
# 将示例数字替换为实际应用 UID
10001
10002
```

- **不需要编辑任何 `.sh`。** 文件只作为数据读取，不会被执行。
- 模块目录内只有一个 `uids.txt`，不再提供易混淆的 `default-uids.txt`。首次全新安装创建空列表；升级保留已有内容。
- 自动去重，最多 32 个不同 UID。非法内容不覆盖当前作用域；保存空列表会清空作用域。初始空列表不会加载内核模块。
- 同一 UID 下的所有进程都会受影响；应用重装后应重新核对 UID。
- 保存列表后约 200 ms 自动更新内核作用域，无需重启手机。已经运行的应用需重新打开，以刷新已有属性副本。

查看应用 UID 和检查配置：

```sh
su -c 'cmd package list packages -U com.example.app'
su -c 'sh /data/adb/modules/adb_socket_hide/load.sh --check-config'
```

`service.sh` 启动基于 inotify 的本地文件监听器，保存时才唤醒并重载 UID；不轮询、不回写全局属性。
也可以点击模块管理器的操作按钮，或执行模块目录中的 `reload.sh` 手动重载。
不要同时启用其他工具的全局 ADB 属性伪装；迁移前应自行保留原配置和恢复方式。

## 状态、暂停和卸载

日志位于模块目录的 `service.log`、`load.log`、`watch.log`。
内核状态位于 `/sys/module/adb_socket_hide_hot/parameters/`，其中 `stats` 提供计数。

```sh
su -c 'sh /data/adb/modules/adb_socket_hide/pause.sh'
```

暂停会停止监听器并关闭隐藏，不卸载内核钩子。现有属性副本需重启目标应用才能清除，彻底移除内核代码需要重启。
卸载脚本会先停用隐藏，随后应重启设备。

## 已知边界

- 仅覆盖原生 arm64 系统调用；不覆盖 32 位兼容调用、io_uring、无线/TCP ADB 或所有调试旁路。
- 属性区域是打开／派生时的快照，同一区域内其他动态属性不会持续同步。
  不应未经测试扩展到日常应用。
- 共享 mm 的多线程进程切换 UID 时不替换继承映射；常规隔离进程（`99000–99999`）在加载 APK 时才完成归属，因此仅对其隐藏套接字与路径，不修改继承的属性映射。
- 内核更新或其他模块改变调用链后，需要重新验证。

## 从源码构建

构建流程面向 arm64 Termux，需要 Python 3.12+、make 和 Clang/LLVM（含 `llvm-strip`）。
DDK 输入固定到 `android16-6.12` 的 SHA-256；准备过程会下载约 440 MiB 数据，并占用数 GiB 空间。

```sh
set -e
mkdir -p .build/ddk
python tools/fetch_headers.py "$PWD/.build/ddk/ddk-headers.tar.gz"
python tools/prepare_ddk.py "$PWD/.build/ddk"
make test loader probe watcher module

# 在目标设备读取 BTF，检查编译时结构布局
su -c 'cat /sys/kernel/btf/vmlinux' > out/runtime.btf
python tools/check_abi.py kernel/adb_socket_hide_hot.ko out/runtime.btf > out/abi-check.json
python tools/package.py
```

输出 ZIP 位于 `out/`。打包工具使用当前设备的 `uname -r` 生成版本限制，因此应在目标设备上打包。
DDK 原始编译器为 Clang 19，本次使用 Termux Clang 21；布局检查和成功编译不代替实机测试。
构建流程不会加载模块。

## 来源与许可证

许可证为 GPL-2.0，见 [LICENSE](LICENSE)。

- `kernel/patch_memory.c`、`kernel/patch_memory.h` 保留 bmax121 的版权说明，源自 KernelSU／SukiSU。
- 上述辅助代码及加载器基于 [SUSFS LKM 固定提交 ca7b829](https://github.com/ymuuuu/susfs4ksu-for-lkm/tree/ca7b829f1b4357c13cbe22f2db95dc394a506b9c)。
- `tools/adbhide_insmod.c` 在其加载器基础上增加只检查模式，并缩短内核地址读取设置的修改窗口。
- 没有编入 SUSFS 的功能层。
