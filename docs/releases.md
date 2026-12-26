# Windows 发布流程

当前推荐发布带离线安装入口的 x64 ZIP。版本号以仓库根目录的 `VERSION` 文件为准，CMake、DLL 文件属性、设置面板和包名自动同步。当前版本为 `0.2.1`。

## 本机打包

安装 Visual Studio C++ 桌面开发工具、CMake 和 PowerShell 7，然后在项目目录运行：

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\scripts\package-release.ps1
```

脚本会自动找到 CMake 和 Visual Studio 自带的微软 VC++ x64 离线运行库，使用独立的 `build-package` 目录构建 Release，运行全部 CTest 测试，然后打包并解压验证。安装文件测试使用独立临时目录，验证重复安装、旧 DLL 被锁定时升级、文件校验和路径范围；不请求管理员权限、不实际安装运行库、不修改本机输入法注册。

输出：

```text
out/releases/private-pinyin-0.2.1-windows-x64.zip
out/releases/private-pinyin-0.2.1-windows-x64.zip.sha256
```

包中包含输入法 DLL、词库工具、测试窗口、图形设置程序、基础词库、安装/卸载入口、使用说明、版本及文件清单，以及带微软签名的 `vc_redist.x64.exe`。使用明确文件列表打包，本地词库、PDB、测试程序和开发构建目录不进入 ZIP。

可指定工具和输出位置：

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\scripts\package-release.ps1 `
  -BuildDir build-package -OutputDir out/releases `
  -CMakePath "C:\工具\CMake\bin\cmake.exe" `
  -RedistPath "C:\安装包\vc_redist.x64.exe"
```

`-ReleaseTag v0.2.1` 会额外要求版本号一致、源码已提交、标签指向当前提交。普通本地打包允许尚未提交的改动，并在 `manifest.json` 中标记 `sourceDirty: true`；正式版本应从干净的版本标签构建。

## GitHub 自动创建 Release 草稿

先将打包脚本、工作流和相关改动提交并推送到 `main`，再为当前提交创建标签：

```powershell
git tag -a v0.2.1 -m "拼音隐私输入法 0.2.1"
git push origin v0.2.1
```

仓库的 **Actions → Windows release** 会构建、测试、打包，并创建附带 ZIP 和 SHA-256 的 **Release 草稿**，默认标记为开发预览版。构建机从微软官方地址获取离线运行库并校验微软签名，下载用户安装时不再联网。工作流使用仓库自带的 `GITHUB_TOKEN`，无需另设个人访问令牌。

构建通过后，到 **Releases** 打开草稿，检查版本、说明和附件，再点击 **Publish release**。草稿创建和正式公开发布是两个独立步骤。

也可在 Actions 手动运行 **Windows release → Run workflow**，先下载构建产物；手动运行不会创建 Release。

下一版本只需修改 `VERSION` 中的版本号、更新 `packaging/RELEASE_NOTES.md`，提交后推送相应标签。不要给不同源码反复使用同一个版本号。

## 手动上传现有包

也可以在仓库的 **Releases → Draft a new release** 选择或创建 `v0.2.1` 标签，填写标题和说明，并将 ZIP 与 `.sha256` 拖入附件区域。GitHub 自动提供的 Source code 压缩包只包含源码；用户安装需要这里上传的 Windows ZIP。

## 下载后的安装

1. 完整解压 ZIP，双击 `install.cmd`，确认管理员提示。安装程序将文件复制到 `%ProgramFiles%\PrivatePinyin\0.2.1`，按需安装附带的 VC++ 运行库，随后注册输入法。
2. 看到“拼音隐私输入法 0.2.1 安装成功！”后，按提示关闭窗口。若运行库要求重启，请先保存工作并重启电脑。
3. 重新打开记事本，按 **Win + 空格** 选择“拼音隐私输入法”。显示“英”时单按 Shift 切换到“中”。输入 `nihao`，用空格选出“你好”。
4. 可删除下载的 ZIP 和解压目录。保留安装目录。详见[安装与启用常见问题](../README.md#安装与启用常见问题)或包内的 `README.txt`。

每个版本使用独立目录，升级不会覆盖应用已加载的旧 DLL。卸载时运行当前安装目录中的 `uninstall.cmd`，本地词库和其他程序共用的 VC++ 运行库会保留。应用退出后，可手动删除旧版本目录。

发布包本身的构建、文件复制、完整性检查、解压执行和 COM 加载已可自动验证；首次正式发布前仍需在干净的 Windows x64 机器上实际安装、切换、升级和卸载，确认 UAC 和目标应用表现。程序目前没有代码签名，当前 Release 定位为开发预览版。

参考：[GitHub Release 管理](https://docs.github.com/en/repositories/releasing-projects-on-github/managing-releases-in-a-repository)、[微软 VC++ 运行库部署](https://learn.microsoft.com/en-us/cpp/windows/redistributing-visual-cpp-files)。
