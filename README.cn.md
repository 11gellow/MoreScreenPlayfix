# MoreScreenPlayfix

[English](README.md) · **简体中文**

Windows 多显示器全屏游戏窗口补偿工具 · V2.6.3

当全屏游戏降低主屏分辨率时，Windows 可能改变副屏的桌面坐标。MoreScreenPlayfix 记录切换前的布局，尽量让窗口保持在原显示器上的相对位置。可选的主屏保护会临时调整越界的后台窗口，并在返回桌面时恢复。

程序不修改显示器排列、游戏分辨率或显卡缩放配置，不注入游戏，不安装服务。登录自启动默认关闭。

## 下载

[下载 V2.6.3 Windows x64 免安装包](https://github.com/11gellow/MoreScreenPlayfix/releases/download/v2.6.3/MoreScreenPlayfix-v2.6.3-win-x64.zip) · [发布说明和 SHA256 校验文件](https://github.com/11gellow/MoreScreenPlayfix/releases/tag/v2.6.3)

请先解压整个 ZIP。手动启动和登录自启动二选一即可。首次使用建议在正常桌面分辨率下双击 StartProtect.cmd 试用。

## 登录自启动

完整解压后，双击 **AutoStart.cmd** 查看当前用户的设置。选择模式后，下次登录 Windows 生效。启动后没有控制台，不写诊断日志。自动模式同时开启副屏补偿和主屏保护。

| 选项 | 效果 |
| --- | --- |
| 1 普通模式 | 在当前用户的启动文件夹创建快捷方式。请保留解压目录，移动后重新启用。 |
| 2 管理员模式 | 适合需要调整管理员窗口的用户。由当前管理员账户授权，复制后台程序到 Program Files 下的专用目录，并创建当前用户登录后延迟 10 秒运行的计划任务。 |
| 3 关闭 | 移除自启动设置，不结束当前实例。 |
| 0 退出 | 不更改设置。 |

建议先在桌面双击 StartProtect.cmd 或 StartProtectAdmin.cmd 测试效果。自启动和手动启动共用单实例保护。若要暂时退出，回到桌面后双击 StopFix.cmd，下次登录仍会自启。

更新或卸载前先运行 StopFix.cmd，再用 AutoStart.cmd 选择 3。若后台文件仍在使用，停止后再次选择 3。更新后请在新目录重新启用自启动。若 Windows 拒绝运行下载的未签名脚本，请先检查来源与文件内容，确认可信后在 AutoStart.ps1 文件属性中解除锁定。受组织策略限制时请联系管理员。

## 构建

使用 Windows 10 1703 或更新版本、PowerShell 和支持 C++17 的 MinGW-w64 g++。将 g++ 加入 PATH。在项目目录运行以下命令。重新编译前，请先返回桌面并退出要覆盖的程序。

~~~powershell
.\build.ps1
~~~

## 使用

在正常桌面分辨率下启动，给程序约一秒记录初始布局，然后切入全屏游戏。一次只运行一个补偿或预览实例。先用预览模式检查候选窗口，退出预览后再启动补偿。

| 入口 | 功能 |
| --- | --- |
| PreviewFix.cmd | 仅预览副屏补偿 |
| PreviewProtect.cmd | 预览副屏补偿及主屏保护 |
| StartFix.cmd | 只补偿副屏，包括全屏视频窗口 |
| StartProtect.cmd | 补偿副屏并保护主屏普通及最大化窗口 |
| StartFixAdmin.cmd / StartProtectAdmin.cmd | 对应的管理员模式，适用于需要调整已提权应用的情况 |
| StopFix.cmd | 停止补偿或预览，建议先回到正常桌面 |

## 工作方式与限制

- 按显示器标识和原点变化计算位移。支持副屏全屏视频窗口。副屏分辨率和 DPI 需保持不变。允许边框少量越界，100% 缩放下最多 2 像素，150% 下最多 3 像素，最高 4 像素。最小化、置顶、工具、附属和正在拖动的窗口等可能被跳过。
- 主屏缩小时串行提交。恢复到较大分辨率时按进程分组，最多四路并发，同进程内保持顺序。显示器集合或主屏改变时重新建立基线。
- 主屏保护只在窗口身份、状态和临时矩形匹配时恢复。保护请求验证超时后保留原始信息，返回原桌面后最多再观察 5 秒，处理迟到的缩放。应用自行排版、限制尺寸或拒绝调整时仍可能无法恢复。
- 工具在布局变化后补偿，切换瞬间仍可能短暂跳动。窗口坐标包含不可见边框。验证结果反映窗口矩形变化，不能代表屏幕实际呈现时间或游戏帧率。

## 本地诊断和测试

补偿日志保存在 logs/fix-*.csv。verified 表示验证通过，verified-late 表示延迟确认，not-verified 表示在验证期限内未确认。启动后前 15 分钟的分段计时写入 logs/stages-*.csv。按窗口句柄配对 submit 和 returned 事件。

Start.cmd 启动独立只读观察器，默认运行 15 分钟，Stop.cmd 可提前停止。安装 Python 3 后可生成 report.csv。另可运行下列命令，在 900 秒内独立采样启动时的候选窗口和前台变化。

~~~powershell
.\Probe.exe 900
~~~

日志可能包含应用名称、进程号、窗口句柄、显示器标识散列、时间和坐标。数据仅保存在本地，分享前请检查内容。

运行测试需要 Python 3 和上述构建环境。

~~~powershell
.\build.ps1 -Tests
'' | .\test_fix.exe
python -m unittest test_analysis
~~~

inspect.exe 可只读检查候选窗口。使用 python replay.py 加上观察器会话目录路径，可回放副屏位移策略。测试程序用自身的隐藏窗口验证 Windows API，不移动用户的应用窗口。
