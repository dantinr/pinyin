# 拼音隐私输入法

**Windows x64 中文拼音输入法。** 默认离线，支持全拼、简拼混输、整句输入和本地学习。你可以在本机管理词库，也可以主动连接自己的同步服务。

[![Windows 发布构建状态](https://github.com/dantinr/pinyin/actions/workflows/release.yml/badge.svg?event=push)](https://github.com/dantinr/pinyin/actions/workflows/release.yml)
[![当前发布版本](https://img.shields.io/github/v/release/dantinr/pinyin?include_prereleases&sort=date)](https://github.com/dantinr/pinyin/releases)
[![发布附件下载量](https://img.shields.io/github/downloads/dantinr/pinyin/total?label=asset%20downloads)](https://github.com/dantinr/pinyin/releases)
[![支持 Windows x64](https://img.shields.io/badge/platform-Windows%20x64-0078D4)](#快速开始)
[![MIT 许可证](https://img.shields.io/github/license/dantinr/pinyin)](LICENSE)

[下载 Windows x64 安装包](https://github.com/dantinr/pinyin/releases) · [安装与启用](#快速开始) · [常见问题](#安装与启用常见问题) · [使用文档](#使用文档) · [反馈问题](https://github.com/dantinr/pinyin/issues)

## 快速开始

适用于 Windows 10 / 11 的 **x64 桌面应用**。安装需要管理员权限。安装包已包含 VC++ x64 运行库，可以离线安装。当前为未签名的开发预览版，请从本项目的发布页下载。

### 1. 下载并完整解压

打开 [Releases](https://github.com/dantinr/pinyin/releases)，展开所选版本的 **Assets（资源）**，下载文件名以 **`-windows-x64.zip`** 结尾的包。`.sha256` 用于校验，`Source code` 是源代码。

右键 ZIP，选择 **全部解压**。打开解压出的文件夹，找到以下文件。请保留整个目录结构。

```text
private-pinyin-版本号-windows-x64/
├─ install.cmd                   双击它开始安装
├─ README.txt                    离线安装与使用说明
├─ scripts/                      安装所需的脚本
├─ data/                         基础词库
└─ …                             程序和其他文件
```

### 2. 运行安装程序

双击 **`install.cmd`**。确认安装包来源可信后，在 Windows 管理员提示中选择“是”。安装程序会复制文件、按需安装运行库并注册输入法。安装成功后，原窗口会显示版本和启用步骤。以下以 0.2.4 为例。

```text
拼音隐私输入法 0.2.4 安装成功！
安装目录为 C:\Program Files\PrivatePinyin\0.2.4

1. 重新打开记事本，点击空白处。
2. 按 Win + 空格，选择「拼音隐私输入法」。
3. 若显示「英」，单按 Shift 切到「中」。输入 nihao，按空格选出「你好」。
```

按任意键关闭窗口。若提示重启，请先保存工作并重启电脑。

### 3. 选中输入法并打出“你好”

1. 重新打开记事本，点击空白处。按住 <kbd>Win</kbd>，点按 <kbd>空格</kbd> 直到选中 **拼音隐私输入法**，然后松开。也可以点击任务栏的输入语言图标选择它。
2. 检查任务栏上显示的是“中”还是“英”。如果是“英”，单独按一下 <kbd>Shift</kbd> 切换到“中”。
3. 输入小写 `nihao`，看到候选词“你好”后按 <kbd>空格</kbd> 确认。如果“你好”排在其他位置，按它前面的数字键。文字出现在记事本中就表示启用成功。

**Win + 空格切换输入法，Shift 切换中英文。** 安装不会改变系统默认输入法。安装前已打开的应用请重新打开。

### 4. 打开设置或设为默认

- **设置和版本**　右键任务栏的“中 / 英”，选择“设置…”。右上角显示版本号。如果看不到图标，在文件资源管理器地址栏输入 `%ProgramFiles%\PrivatePinyin`，打开相应版本目录，双击 `private_pinyin_settings.exe`。
- **设为默认（可选）**　在 Windows 设置中搜索“高级键盘设置”，打开后在“替代默认输入法”下选择“拼音隐私输入法”。若启用了按应用窗口分别记忆输入法，部分窗口会继续使用上次的选择。

## 安装与启用常见问题

| 遇到的情况 | 处理方法 |
| --- | --- |
| 没有 `install.cmd`，或提示缺少文件 | 检查是否下载了 `-windows-x64.zip`。重新完整解压到新文件夹。隐藏扩展名时，文件可能显示为 `install`，类型为“Windows 命令脚本”。 |
| Windows 提示未知发布者或阻止运行 | 当前程序尚未签名。核对发布页和下载的文件。来源不明时停止安装，受管理的电脑请联系管理员。 |
| 按 Win + 空格找不到输入法 | 先确认安装窗口显示成功，再按下方步骤检查简体中文键盘。若仍未出现，保存工作、注销并重新登录 Windows 后再试。 |
| 仍显示旧版名称或旧候选 | `0.2.1` 起使用新名称。先确认安装的版本，再完全退出并重新打开相应应用。旧发布包的名称和功能以该版本为准。 |
| 只打出英文字母 | 确认选中“拼音隐私输入法”，关闭 Caps Lock，切到“中”，在普通文本框输入小写 `nihao`。按空格选词，按 Enter 会提交拼音原文。 |
| 记事本可用，某个应用不可用 | 在该应用中再次选择输入法，确认使用 x64 桌面应用。密码和 PIN 框直接输入。当前不支持 32 位应用、原生 ARM64 应用或安全桌面。 |

**检查简体中文键盘**

- **Windows 11**　设置 → 时间和语言 → 语言和区域 → 中文（简体，中国）旁的“…” → 语言选项 → 键盘。
- **Windows 10**　设置 → 时间和语言 → 语言 → 首选语言 → 中文（简体，中国）→ 选项 → 键盘。

如果缺少简体中文，可在“首选语言”中添加，无需更改 Windows 显示语言。若键盘列表中没有“拼音隐私输入法”，点“添加键盘”，在可选列表中找到它后添加。仍未列出时，请重新运行完整安装包中的 `install.cmd` 并查看提示。参阅 [微软的语言和键盘设置指南](https://support.microsoft.com/zh-cn/windows/hardware/input-devices/manage-the-language-and-keyboard-input-layout-settings-in-windows)。

## 更新与卸载

- **更新**　完整解压新版，运行新版的 `install.cmd`，重新打开需要输入的应用。每个版本单独安装，原有本地词库和学习记录会保留。程序文件名和数据目录沿用 `PrivatePinyin` / `private_pinyin`。
- **清理**　安装成功后可删除下载的 ZIP 和解压文件夹。请保留当前安装目录 `%ProgramFiles%\PrivatePinyin\版本号`。
- **卸载**　打开当前安装目录，双击 `uninstall.cmd` 并确认管理员提示。卸载会关闭云同步和登录启动项，保留本地词库和共用运行库。退出使用输入法的应用后，可以手动删除该版本的程序目录。

详见[安装包内的离线说明](packaging/README.txt)和[发布与安装文档](docs/releases.md#下载后的安装)。

## 核心能力

| 用途 | 当前支持 |
| --- | --- |
| 少打一些拼音 | 全拼、简拼和混输；补全最后一个尚未打完的音节，例如 `niha` 可选“你好”。 |
| 连续输入一句话 | 按本地词库离线组词；整句不合适时可先确认一段，再继续改选剩余拼音。 |
| 复用自己的表达 | 默认开启本地学习，记住确认的词语、完整读音与选择次数；分段组成的新词和已确认长句也能复用。 |
| 适应近期用词 | [近期词频与上下文](docs/input-guide.md#近期词频与上下文)帮助区分同音词。在“四川”后输入 `chengdu` 优先推荐“成都”，在“完成”后优先推荐“程度”。 |
| 调整候选顺序 | 本地学习开启时，[右键候选](docs/input-guide.md#右键管理候选)可以置顶、降频、屏蔽、重置学习权重或删除自造词。 |
| 切换中英文与标点 | 单独按 Shift 或点击“中 / 英”切换；支持中文标点、保留大小写的英文组合输入，以及试用中的自动英文识别。 |
| 管理自己的词库 | 基础词、导入词和学习记录在同一个词库里。可以在设置中导入、导出，也可以通过 CLI 编辑。 |
| 查看与维护使用数据 | 本地输入量、估算速度、每日统计及最近 30 天新词增长曲线；脚本或用户自己的 Agent 可通过返回 JSON 的 CLI 管理词库。 |

以下是几种常见输入方式。实际候选顺序会受词库、读音和使用记录影响。

| 输入 | 可以得到的候选 | 方式 |
| --- | --- | --- |
| `nihao` | 你好 | 全拼 |
| `nh` / `nhao` | 你好 | 简拼 / 混输 |
| `niha` | 你好 | 末尾音节补全 |
| `wozaibeijingshangban` | 我在北京上班 | 离线整句组词 |

常用按键与输入规则见[输入指南](docs/input-guide.md)，词库范围与数量集中维护在[基础词库说明](data/README.md)。

## 隐私与数据

**不记录逐键日志或完整输入流水，不等于不保存输入内容：本地学习会保存你确认的词语，也可能包括完整长句。** 普通隐私文本框仍可输入并学习；密码 / PIN 框直接输入，不做中文转换或学习。

| 项目 | 当前行为 |
| --- | --- |
| 默认是否联网 | 默认离线，无遥测和剪贴板访问。输入法 DLL 本身不发起网络请求；可选同步由独立程序 `private_pinyin_sync.exe` 执行。 |
| 本地学习 | 系统输入法默认开启；成功确认后保存词语或长句、完整读音和选择次数，也保存明确分段确认的多音节词。不保存取消的组合、直接提交的拼音原文或英文原文输入。 |
| 本地统计 | 保存每日中文确认字数、上屏次数、有效输入时长及每日新增词汇数量；不含原文、拼音、应用名称或逐次输入时间戳。速度由汇总数据估算。 |
| 上下文 | 本地学习开启时，普通文本框只临时使用光标前紧邻的最多 4 个汉字。相邻上屏搭配仅在本次聚焦期间使用，切换输入框或失焦后清除。 |
| 数据位置 | `%USERPROFILE%\PrivatePinyin\dictionary.db` 保存词语、完整读音、排序权重、选择和改选次数、近期词频汇总、更新日期及本机候选偏好。详见[升级与数据说明](docs/user-data.md)。 |
| 文件是否加密 | 词库、统计和备份为本地明文，其他有权限的本机程序可以读取。同步令牌例外，使用 Windows 当前用户的 DPAPI 加密保存；同步地址不加密。 |
| 如何开启同步 | 设置 →“云同步…”→ 填写自己的服务地址及可选令牌 → 勾选启用并保存。首次立即同步，此后约每 10 分钟同步，登录后恢复；服务需支持 GET、条件 PUT 和强 ETag。 |
| 同步发送什么、到哪里 | 仅向你指定的服务同步有选择次数的词句、读音、次数和变更日期。同步会传输完整的合并档案，不上传整个数据库、统计或本地设置。 |
| 关闭学习 | 停止使用和新增学习记录，丢弃尚未保存的选择。基础词和导入词仍可用，数字统计继续累计。 |
| 清空学习记录 | 清除选择次数、改选次数和近期词频，移除只由学习产生的词。保留手动设置的候选偏好、基础词、手工导入词、迁移的主词和辅词、统计、旧文件、备份及云端数据。 |
| 关闭同步 | 停止后台同步并移除登录启动项，保留本地与服务端已有数据；不改变本地学习开关。 |

学习与同步是**两个独立开关**：关闭学习不会停止同步已有学习记录，关闭同步也不会停止本地学习。**同步采用增量合并，不传播删除：清空学习记录后，云端词条可能在下次同步恢复。** 如需清理所有副本，先在所有设备关闭同步，再分别处理本地文件、备份与服务端档案，详见[同步合并与删除规则](docs/cloud-sync.md#合并与日期)。

学习开关可通过“中 / 英”右键菜单调整，也可在安装目录打开 PowerShell，运行：

```powershell
.\private_pinyin.exe --ime-learning status
.\private_pinyin.exe --ime-learning off
# 以下命令会清空学习记录；请先按上文处理同步并备份。
.\private_pinyin.exe --ime-learning clear
```

重新开启使用 `--ime-learning on`。导出文件同样可能包含个人表达，请按个人数据保管。

## 使用文档

| 文档 | 内容 |
| --- | --- |
| [输入指南](docs/input-guide.md) | 选词、分段改选、简拼、补全及中英文输入 |
| [状态与设置](docs/settings.md) | 打开设置、语言栏按钮、学习与标点开关 |
| [统一词库](docs/personal-dictionaries.md) | 导入、备份、短词学习与隐私 |
| [旧版迁移](docs/local-dictionary-sync.md) | 原主词库、学习记录和已启用的主题词如何保留 |
| [词库命令](docs/agent-dictionaries.md) | 查询、补词、导出和 JSON 接口 |
| [学习记录云同步](docs/cloud-sync.md) | 服务要求、自建示例、传输内容及清理规则 |
| [输入统计](docs/input-statistics.md) | 输入量、速度口径、每日新增及增长曲线 |
| [数据目录与迁移](docs/user-data.md) | 文件位置、旧版迁移、备份及故障检查 |
| [基础词库](data/README.md) | 当前规模、来源、格式和质量边界 |
| [发布与安装](docs/releases.md) | 打包、版本规则、安装、更新和卸载 |

## 当前限制

- **平台：** 当前发布包及输入法 DLL 面向 Windows x64（AMD64）桌面应用；暂不支持 32 位应用、原生 ARM64、AppContainer、安全桌面或触摸键盘。
- **输入功能：** 尚不支持双拼、模糊音和拼写纠错；末尾补全只补最后一个已输入音节，不预测后续音节或修复中间漏字。
- **候选质量：** 整句组词基于词库与启发式权重，不是训练过的语言模型。同音词、多音字和长句可能需要改选；基础词库尚未经过独立语言专家审校或真实语料词频评估。
- **试用功能：** 自动英文识别默认开启，依赖常用词表，未知单词、人名和中英歧义可能误判，可用 Shift 手动切换。
- **兼容性与签名：** 已有 TSF、候选窗口、运行库兼容性及安装包自动测试，不代表所有应用均已验证。项目程序尚未代码签名；正式签名、更多真实应用验证与候选质量评测仍是后续工作。

## 开发与贡献

使用 **C++17、Windows SDK / TSF、CMake**，不依赖第三方输入法引擎。先安装 Visual Studio 的“使用 C++ 的桌面开发”工作负载及 CMake，在仓库根目录运行：

```powershell
cmake -S . -B build -A x64 -DBUILD_TESTING=ON
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

PowerShell 7 和 Python 3 可启用相应 CLI、安装包及 HTTP 同步集成测试。测试覆盖词库、输入状态、学习、TSF 上屏与焦点、候选窗口、统计、同步和打包；个人数据测试使用独立临时目录。无需系统注册即可运行 `build\Release\private_pinyin_demo.exe` 体验实际 TSF 组合输入，前提是已安装匹配的 VC++ 运行库。

| 模块 | 入口 |
| --- | --- |
| 词库、候选与组合状态 | `src/lexicon.cpp`、`src/sentence_decoder.cpp`、`src/input_session.cpp` |
| Windows TSF 与候选窗口 | `src/ime/` |
| 本地学习与词库管理 | `src/unified_dictionary.cpp`、`src/learning_dictionary.cpp`、`src/user_store.cpp` |
| 设置、统计与独立同步 | `src/settings_main.cpp`、`src/input_statistics.cpp`、`src/vocabulary_growth.cpp`、`src/sync_*.cpp`、`src/dictionary_sync.cpp` |
| CLI 与测试 | `src/main.cpp`、`src/dictionary_cli.cpp`、`tests/` |

开发注册 / 卸载、CLI 调试、算法边界、TSF 回调和锁机制见[开发文档](docs/development.md)。欢迎通过 [Issues](https://github.com/dantinr/pinyin/issues) 提交问题，附 Windows 与应用版本、应用架构、输入法版本、拼音及复现步骤；涉及本地词库时请提供脱敏的最小样例。

## 开源许可

项目代码、文档和自编词库采用 [MIT License](LICENSE)，允许使用、修改、分发和商用，包括闭源衍生版本；分发时须保留版权及许可声明。软件按原样提供，不作担保。

常用词扩充使用 jieba 与 phrase-pinyin-data 的 MIT 数据，常用单字补充使用 Unicode Unihan 数据。来源、筛选方式与上游许可见[第三方数据声明](THIRD_PARTY_NOTICES.md)。当前词库规模见[词库说明](data/README.md)。

角色主题图标涉及的第三方角色与商标权利，以及随发布包携带的 Microsoft 运行库，授权范围见 [NOTICE](NOTICE)；本项目的 MIT 许可不代替第三方授权。
