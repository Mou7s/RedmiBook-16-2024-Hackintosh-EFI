# lid-pseudo-sleep（合盖伪休眠原生守护进程）

适用于 RedmiBook 16 2024（S0ix / `SleepDisabled=1` 无法稳定使用 S3 睡眠的日常场景）。

采用纯 C 编写，**零轮询、零子进程 fork、零定时唤醒**，仅链接 `-framework IOKit -framework CoreFoundation`，平时阻塞在 `CFRunLoopRun()` 中等待内核推送事件：

- **合盖事件**：通过 `IOServiceAddInterestNotification` 订阅 `IOPMrootDomain` 的 `kIOGeneralInterest`（响应 `kIOPMMessageClamshellStateChange` 等变化），直接用 `IORegistryEntryCreateCFProperty` 读取 `AppleClamshellState`。
- **供电切换**：通过 `IOPSNotificationCreateRunLoopSource` 订阅 AC ↔ 电池切换，直接读取 `IOPSCopyPowerSourcesInfo` + `IOPSGetProvidingPowerSourceType`。
- **功耗调节**：直接调用 `sysctlbyname()` 读写 `debug.hybridpm.epp` 与 `debug.hybridpm.pl1_w`（自动适配 4/8 字节整数）。
- **状态恢复**：进入合盖+电池供电时原子保存原值至 `/var/run/lid-pseudo-sleep.state`；开盖、插电或收到 `SIGTERM`/`SIGINT` 时立即恢复并清理状态文件，异常退出后下次启动也会自动恢复。

## 文件说明

- `lid-pseudo-sleep.c`：原生事件驱动守护进程源码
- `lid-pseudo-sleep`：编译后的二进制文件（也可由 `install.sh` 自动编译）
- `com.redmibook.lid-pseudo-sleep.plist`：LaunchDaemon 配置（通过 `ProgramArguments` 传入 `--epp` / `--pl1` / `--log`）
- `install.sh` / `uninstall.sh`：一键安装与卸载脚本

## 编译与测试（无需 root，不修改系统设置）

```bash
# 编译
clang -O2 -Wall -Wextra -Werror \
  -framework IOKit -framework CoreFoundation \
  -o tools/lid-pseudo-sleep/lid-pseudo-sleep \
  tools/lid-pseudo-sleep/lid-pseudo-sleep.c

# 查看当前合盖、供电、HybridPM 参数与已保存状态
./tools/lid-pseudo-sleep/lid-pseudo-sleep --status

# 干跑监听（只记录事件，不写入 sysctl 或状态文件；Ctrl-C 退出）
./tools/lid-pseudo-sleep/lid-pseudo-sleep --dry-run
```

## 安装与卸载

```bash
# 安装并启动 LaunchDaemon
sudo ./tools/lid-pseudo-sleep/install.sh

# 查看运行日志
tail -f /var/log/lid-pseudo-sleep.log

# 卸载并自动恢复参数（保留日志）
sudo ./tools/lid-pseudo-sleep/uninstall.sh

# 完全卸载（同时删除日志与状态文件）
sudo ./tools/lid-pseudo-sleep/uninstall.sh --purge
```

## 常用参数

修改 `/Library/LaunchDaemons/com.redmibook.lid-pseudo-sleep.plist` 中的 `ProgramArguments` 后执行 `sudo launchctl kickstart -k system/com.redmibook.lid-pseudo-sleep`：

| 参数 | 默认值 | 说明 |
| --- | --- | --- |
| `--epp <0-255>` | `220` | 合盖电池供电时的 `debug.hybridpm.epp` |
| `--pl1 <5-100>` | `10` | 合盖电池供电时的 `debug.hybridpm.pl1_w`（W） |
| `--state <path>` | `/var/run/lid-pseudo-sleep.state` | 状态文件路径 |
| `--log <path>` | stdout | 可选日志文件（超过 256 KiB 自动轮转至 `.1`） |
| `--status` | — | 打印当前状态并退出 |
| `--dry-run` | — | 仅监听并打印状态切换，不修改 sysctl |
| `--restore` | — | 从状态文件恢复参数并退出 |
