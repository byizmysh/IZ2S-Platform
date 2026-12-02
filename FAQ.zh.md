# 常见问题

[English](FAQ.md) · [Русский](FAQ.ru.md) · [简体中文](FAQ.zh.md) · [Español](FAQ.es.md)

[完整安装指南（英文）](docs/INSTALLATION.md)

## 1. 首次安装需要什么？

需要系统版本为 **23.0.1** 的 Nintendo Switch 2、**Nintendo Switch 1 版 Civilization VII 1.0.0 实体卡带**、microSD 卡、配有兼容 Wi-Fi 网卡的原生 Linux 电脑，以及从您自己的 Switch 1 获取的 `prod.keys`。启动游戏前，将主机界面语言设为 English，USB 键盘语言设为 English (US)。本版本仅提供 Linux 安装包。

## 2. 应该在哪里设置语言？

界面语言：`HOME → 系统设置 → 主机 → 语言 → English`。USB 键盘：`HOME → 系统设置 → 控制器与配件 → USB 键盘 → English (US)`。请在启动游戏前完成。Windows 和 WSL 不是本版本支持的安装环境。

## 3. SD 压缩包应该解压到哪里？

在电脑上解压 `IZ2S-0.5.0-linux.zip`，在 `install.sh` 旁找到 `iz2sciv-core-sd.zip`。将这个 SD 压缩包解压到卡的根目录，使路径以 `SD:/iz2s/` 开头。需要时也可以从面板重新下载。更新时合并文件夹并替换压缩包中同名文件。保留 `Nintendo`、其他应用、BIOS、游戏、存档和设置；保留随附许可证，写入完成后安全弹出。KaiHEN 需单独下载；DualBoot 已验证兼容 KaiHEN 20261201.1。

## 4. 什么时候要完整重做安装流程？

更新后可继续使用兼容的存档。如果需要更换存档、从其他加载器迁移，或启动失败超过七次，请完整重做安装流程。在第 3 步通过 `HOME → System Settings → Data Management → Delete Save Data → Civilization VII → Your profile` 清除所选用户的所有《文明 VII》存档。

## 5. 连接后还需要手动安装存档吗？

不需要。“连接并安装存档”会恢复电脑 Wi-Fi、验证主机加载器，并自动写入 `IZ2SCIV.Civ7Save`。在完成之前保持 Awaiting payload 画面打开。若安装失败，面板会提供重试；没有收到确认的写入不会被视为成功。

## 6. 自动安装会删除其他游戏存档吗？

自动安装只替换 `IZ2SCIV.Civ7Save`。如果完整重做安装流程或从其他加载器迁移，请在第 3 步手动清除所选用户的所有《文明 VII》存档。此操作也会删除该用户的个人《文明 VII》存档。

## 7. 找不到主机 IP 怎么办？

展开“会话状态”正下方的 IP 设置。搜索并验证建议地址，或输入主机屏幕显示的 IP。保持 Awaiting payload 打开，并确认电脑 Wi-Fi 已恢复。FTP 可用并不能证明游戏加载器已准备好。

## 8. 安装后如何启动？

安装或替换启动存档后，请完整重启主机一次，然后打开 Civilization VII 并选择 Load Game。等待 IZ2S CORE IS RUNNING，再通过 HOME → X 关闭 Civilization VII，不要再次重启主机。在 DualBoot 模式下，对 Switch 1 或 Switch 2 游戏按住 R 并按 A 可打开 IZ2S；按住 L 并按 A 可打开 KaiHEN。仅 KaiHEN 模式下，R + A 打开 KaiHEN，R + L + A 打开备用 IZ2S。必要时再重复一次按住相应按键的启动操作。完整的错误处理与重试步骤见[安装指南](docs/INSTALLATION.md#4-launch-iz2s)。

## 9. 如何配置 PC Link 或 FTP？

要使用 PC Link，请打开**启动 → 配置 PC Link**，输入主机的本地 IPv4 地址，然后点击**启动 PC Link**。下载 `pc-link.cfg` 并保存到 `SD:/iz2s/pc-link.cfg`。重新打开 IZ2S，然后按 **R + L3**。电脑和主机须在同一本地网络。如果另一 IZ2S 面板正在使用 PC Link，请先在该面板暂停它。

在主机上启动 IZ2S 后，按 **L + R3**，再在面板中点击**连接 FTP**。首次复制文件到 SD 卡时，IZ2S 自带的 FTP 尚不可用。

## 10. 为什么启动慢，或者出现 sd-verify？

新的着色器或驱动缓存可能需要编译。本修订版修复了缓存替换失败导致每次启动都重新编译的问题。请保留本机缓存，不要复制其他主机的缓存。出现 sd-verify 时，应对照运行时及已安装启动存档的清单检查文件大小与 SHA-256。使用同一套匹配文件，必要时重新安装对应存档。

## LayeredFS

完成 **Civ7 → Load Game → CORE IS RUNNING** 后，通过 **HOME → X** 关闭 Civilization VII。在 DualBoot 模式下，对 Switch 1 或 Switch 2 游戏使用 **R + A** 可打开 IZ2S，使用 **L + A** 可打开 KaiHEN。使用模组时，请正常启动 Switch 1 或 Switch 2 游戏，**不要按 R 或 L**。

LayeredFS 在主机上运行，无需电脑服务器，也无需保持电脑面板开启。主机完全重启后，再次通过 Civ7 → Load Game 激活即可，无需每次重新安装启动存档。

请使用与游戏版本及发行版本匹配的模组。添加、替换或删除模组前，请完全关闭游戏。
