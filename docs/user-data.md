# 共享个人数据与旧目录迁移

当前默认目录为 `%USERPROFILE%\PrivatePinyin`，例如 `C:\Users\用户名\PrivatePinyin`。输入法、设置程序和 Agent CLI 共用这一目录：

| 文件或目录 | 用途 |
| --- | --- |
| `dictionary.db` | 唯一的活动词库，包含词语、读音、权重、选择和改选次数、近期使用量和更新日期，以及本机候选偏好 |
| `dictionary.db.lock` | 多个程序共用的写入锁 |
| `statistics.tsv` | 按日期汇总的中文输入字数、上屏次数和有效输入时间，不含原文 |
| `vocabulary-growth.tsv` | 词库统计起始日期及每日新增字词数，不含词语 |
| `words.user.tsv.*.disabled` | 本地学习、中文标点、自动英文的关闭标记 |
| `words.user.tsv.icon-rotation.enabled` | 个性化设置中状态图标轮换的开启标记；默认无此文件 |
| `words.user.tsv.candidate-colors` | 自定义候选窗底色和选中行背景色；恢复系统配色时删除，不参与词库同步 |
| `ico\*.ico` | 用户添加的状态图标，单色轮廓显示，不参与词库同步 |
| `icon-rotation.cursor` | 上次轮换的图标文件名，多个应用共享，不含输入内容 |
| `backups` | 云端合并前的本地词库备份及旧版历史备份 |
| `dictionary.db.sync.settings` | 云同步开关、地址和由 Windows 当前用户加密保存的令牌 |
| `dictionary.db.sync.status` | 最近同步尝试、最近成功时间和结果，不含词条 |
| `dictionary.db.sync.request` | 请求后台程序立即同步的本地标记 |
| `migration` | 旧文件的迁移快照、完成记录和错误记录 |

旧版默认目录为 `%LOCALAPPDATA%\PrivatePinyin`。Windows 的 MSIX AppData 虚拟化可能让同一逻辑路径对应不同内容：普通应用访问共享原件，而商店应用访问 `%LOCALAPPDATA%\Packages\包族名称\LocalCache\Local\PrivatePinyin` 中的私有副本。因此，文件查看器中有记录，也不代表另一个应用里的旧版输入法能读到它。当前默认目录位于 AppData 之外。[微软的虚拟化说明](https://learn.microsoft.com/en-us/windows/msix/desktop/flexible-virtualization)解释了私有副本的读取优先级与用户目录其他位置的行为。

首次启用新版，请参阅[旧版迁移](local-dictionary-sync.md)。旧版 TSV 文件保留供核对。设置标记沿用原文件名前缀，避免升级改变学习、标点和个性化偏好。基础词表只用于建库、基础词表更新和故障回退。

旧 AppData 和 MSIX 目录下的学习文件按实际来源各迁移一次。成功的迁移会留下快照和完成标记，损坏文件会记录在 `migration/errors.txt`。修复后再打开输入法。请勿删除迁移标记，否则可能重复导入已清理的旧数据。

本地数据库、统计、历史文件、导出与备份均未加密。同步令牌由 Windows 当前用户的 DPAPI 保护。备份和清空规则见[统一词库](personal-dictionaries.md)。
