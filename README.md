# TrafficMonitor Codex Usage

本地自研的 TrafficMonitor 插件，用于显示 Codex 限额使用率。

## 设计原则

- 只读 `%CODEX_HOME%\sessions` 或 `%USERPROFILE%\.codex\sessions` 下的 JSONL 文件。
- 不联网，不上传会话文件，不读取或展示对话正文。
- 只接受顶层 `type=event_msg`、`payload.type=token_count` 的真实限额事件。
- 只识别当前 Codex 使用的 `window_minutes=10080`（7 天）额度窗口。
- 已过重置时间的数据直接失效，不使用旧会话回填。
- 当前 payload 未提供有效 7 天窗口时显示 `--`。

## 显示项目

- `codex`：Codex 7 天额度已使用百分比。

## 构建

需要 Visual Studio 2022 C++ 桌面开发工具：

```powershell
.\scripts\build.ps1
```

输出文件：`build\x64\Release\LocalCodexUsage.dll`。

## 测试

构建脚本会先生成插件和测试程序，再运行测试。测试覆盖：

- `primary=10080` 和 `secondary=10080` 均能识别为 7 天额度；
- 旧的 `300` 分钟窗口会被忽略；
- 过期的 7 天额度不会回填；
- `remaining_percent` 到已用百分比的转换；
- 非顶层 token_count 事件不会被误识别。

## 安装手册

### 使用条件

- Windows 10/11 x64；
- TrafficMonitor x64 版；
- 本机已经使用过 Codex，并且 `%CODEX_HOME%\sessions` 或
  `%USERPROFILE%\.codex\sessions` 中存在额度事件；
- 不需要安装 HWiNFO、PawnIO 或其他硬件监控组件。

### 从 Release 安装（推荐）

1. 在仓库的 [Releases](https://github.com/gaolei-mark43/trafficmonitor-codex-usage/releases)
   页面下载 `LocalCodexUsage_v*_x64.zip`。
2. 解压 ZIP，得到 `LocalCodexUsage.dll`。
3. 从系统托盘彻底退出 TrafficMonitor。只关闭设置窗口是不够的。
4. 打开 TrafficMonitor 程序目录。该目录中应当能看到
   `TrafficMonitor.exe`。
5. 将 `LocalCodexUsage.dll` 复制到程序目录下的 `plugins` 文件夹：

   ```text
   TrafficMonitor\
   ├─ TrafficMonitor.exe
   └─ plugins\
      └─ LocalCodexUsage.dll
   ```

6. 如果 Windows 阻止了 DLL，右键单击 DLL，选择“属性”，勾选“解除锁定”
   后确定；也可以在 PowerShell 中执行：

   ```powershell
   Unblock-File 'C:\path\to\TrafficMonitor\plugins\LocalCodexUsage.dll'
   ```

7. 重新启动 TrafficMonitor，在任务栏窗口的显示项目设置中启用
   `codex`。该项目显示 Codex 7 天额度的已使用百分比。

升级时先退出 TrafficMonitor，再用新版 `LocalCodexUsage.dll` 覆盖旧文件，
然后重新启动 TrafficMonitor。

### 从源码安装

安装 Visual Studio 2022 的“使用 C++ 的桌面开发”工作负载，然后在仓库目录
执行：

```powershell
.\scripts\build.ps1
.\scripts\install.ps1 -TrafficMonitorDir 'C:\path\to\TrafficMonitor'
```

安装脚本会检查 TrafficMonitor 是否已退出，将 x64 Release DLL 复制到
`plugins` 文件夹，并解除下载文件锁定。

### 故障排查

- **显示 `--`**：本机暂时没有仍然有效的 7 天额度事件。使用 Codex 发起一次
  请求，等待本地会话写入最新额度数据后再查看。
- **显示项目中没有 `codex`**：确认使用的是 TrafficMonitor x64 版，DLL 位于
  与 `TrafficMonitor.exe` 同级的 `plugins` 文件夹中，并且复制 DLL 后已经彻底
  重启 TrafficMonitor。
- **插件无法加载**：检查 DLL“属性”中是否有“解除锁定”，并确认没有把整个
  ZIP 文件直接放入 `plugins` 文件夹。
- **数值没有立即变化**：额度只在 Codex 写入新的 `token_count` 事件后更新；
  插件不会估算或联网查询额度。
- **需要卸载**：彻底退出 TrafficMonitor，删除
  `plugins\LocalCodexUsage.dll`，再启动 TrafficMonitor。

## 许可证

项目采用 GPL-3.0-only。`include/PluginInterface.h` 来自 TrafficMonitor 官方插件接口。
