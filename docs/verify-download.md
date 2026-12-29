# 验证下载的 ZIP

从 [v0.1.1 发布页](https://github.com/dkeryyyy/FM24Pro/releases/tag/v0.1.1) 下载适合自己系统的 ZIP 和 [SHA256SUMS](https://github.com/dkeryyyy/FM24Pro/releases/download/v0.1.1/SHA256SUMS)。校验可以帮你发现文件损坏或版本混用。文件和校验值都应来自你信任的发布者。

**Windows**　用资源管理器打开下载目录，在地址栏输入 `powershell` 并回车，执行下面一行。

```powershell
Get-FileHash -Algorithm SHA256 -LiteralPath .\FM24Pro-0.1.1-windows-epic-x64.zip | Select-Object -ExpandProperty Hash
```

**Mac**　如果文件在“下载”目录，打开终端执行下面一行。文件在其他位置时，可以在 `shasum -a 256 ` 后将 ZIP 拖入终端并按回车。

```sh
shasum -a 256 "$HOME/Downloads/FM24Pro-0.1.1-macos-epic-arm64.zip"
```

用文本编辑器打开 `SHA256SUMS`，核对**对应文件名**旁的 64 位字符，大小写可忽略。如果不符，请停止安装并重新下载。确认无误后返回 [安装步骤](../README.md)。
