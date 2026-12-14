# 统一词库命令

`private_pinyin.exe lexicon help` 列出当前命令。命令返回一行 UTF-8 JSON，成功时退出码为 0。默认操作与系统输入法共享的 `dictionary.db`。查询结果可能包含已学词句，导出文件含完整词库和次数。经用户授权后再查询、导出或修改相关内容。

```powershell
.\private_pinyin.exe lexicon list
.\private_pinyin.exe lexicon query --pinyin shiji --limit 9
.\private_pinyin.exe lexicon upsert --text "隐私保护" --pinyin "yin si bao hu" --weight 6000
.\private_pinyin.exe lexicon remove --text "隐私保护" --pinyin "yin si bao hu"
.\private_pinyin.exe lexicon validate --file .\普通三列词表.tsv
.\private_pinyin.exe lexicon import --file .\普通三列词表.tsv
.\private_pinyin.exe lexicon export --file .\完整备份.tsv
```

- `list` 返回数据库位置、读音数、字词数和选择次数。`query` 使用当前学习开关和输入法排序。只需查询安装包时，可用不读取学习记录的 `--query` 或 `--sentence`。
- `upsert` 设置指定词语和完整读音的导入权重。排序取内置及导入权重较大值。`remove` 删除指定条目及其选择次数，更新安装包基础词表后可能再次加入内置词。
- `validate` 校验普通的三列 TSV。`import` 也接受完整导出和带格式标头的旧学习记录。`export` 拒绝覆盖已有文件。详见[备份和导入](personal-dictionaries.md#备份和导入)。
- 默认命令不再接受 `--name` 和主题开关。旧的 `--root` 接口仅用于在指定的独立目录离线整理旧版 TSV，操作不会动态挂载到输入法。不要把主数据目录用作临时工作区。
