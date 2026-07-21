# TrafficMonitor Codex Usage

本地自研的 TrafficMonitor 插件，用于显示 Codex 限额使用率。

## 设计原则

- 只读 `%CODEX_HOME%\sessions` 或 `%USERPROFILE%\.codex\sessions` 下的 JSONL 文件。
- 不联网，不上传会话文件，不读取或展示对话正文。
- 只接受顶层 `type=event_msg`、`payload.type=token_count` 的真实限额事件。
- 按 `window_minutes` 映射额度窗口：`300` 为 5 小时，`10080` 为 7 天。
- 已过重置时间的数据直接失效，不使用旧会话回填。
- 当前 payload 未提供的窗口显示 `--`。

## 显示项目

- `C5H`：Codex 5 小时额度已使用百分比。
- `C7D`：Codex 7 天额度已使用百分比。

## 构建

需要 Visual Studio 2022 C++ 桌面开发工具：

```powershell
.\scripts\build.ps1
```

输出文件：`build\x64\Release\LocalCodexUsage.dll`。

## 测试

构建脚本会先生成插件和测试程序，再运行测试。测试覆盖：

- 新格式中 `primary=10080` 正确映射到 7 天；
- 旧格式中 `primary=300`、`secondary=10080` 的映射；
- 过期限额不会回填；
- `remaining_percent` 到已用百分比的转换；
- 非顶层 token_count 事件不会被误识别。

## 安装

先退出 TrafficMonitor，然后执行：

```powershell
.\scripts\install.ps1 -TrafficMonitorDir 'C:\path\to\TrafficMonitor'
```

重新启动 TrafficMonitor 后，在“显示项目”中启用 `Codex 5小时` 和 `Codex 7天`。

## 许可证

项目采用 GPL-3.0-only。`include/PluginInterface.h` 来自 TrafficMonitor 官方插件接口。

