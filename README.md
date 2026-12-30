<p align="center">
  <img src="assets/kaelo.svg" width="88" height="88" alt="Kaelo 折纸飞鸟">
</p>
<h1 align="center">Kaelo</h1>
<p align="center">
  <strong>Windows 数据恢复工具</strong><br>
  只读扫描本机分区或磁盘镜像，预览文件内容，再将副本保存到另一块磁盘。
</p>
<p align="center">
  <a href="https://github.com/print-yuhuan/Kaelo/releases/download/v1.0/Kaelo_v1.0_Windows_x64.exe"><strong>下载 Windows x64 版</strong></a> &nbsp;·&nbsp;
  <a href="https://github.com/print-yuhuan/Kaelo/releases/download/v1.0/Kaelo_v1.0_Sample.zip">示例镜像</a> &nbsp;·&nbsp;
  <a href="docs/guide.md">使用指南</a> &nbsp;·&nbsp;
  <a href="docs/build.md">源码构建</a> &nbsp;·&nbsp;
  <a href="https://github.com/print-yuhuan/Kaelo/releases/tag/v1.0">v1.0 发布说明</a>
</p>

> [!IMPORTANT]
> **先保护源盘。** 请停止向丢失文件的磁盘写入，把程序下载到另一块物理磁盘，恢复副本也保存在另一块物理磁盘上。已有原始镜像时，优先扫描镜像。

[![Kaelo 数据恢复首页，演示如何选择本机分区、磁盘镜像和扫描方式](docs/screenshots/home.png)](docs/screenshots/home.png)

## 第一次使用

适用于 **Windows 10 / 11 x64**，需要 OpenGL 3.3 和系统中文字体。下载后直接运行，无需安装。普通权限即可打开镜像，读取本机分区时会申请管理员权限。

<details>
<summary>核对下载文件的 SHA-256</summary>

把<a href="https://github.com/print-yuhuan/Kaelo/releases/download/v1.0/Kaelo_v1.0_Windows_x64.exe.sha256">校验清单</a>和程序下载到同一目录，保留原文件名。在该目录打开 PowerShell，执行以下命令。返回 `True` 表示两者一致。

```powershell
$file = 'Kaelo_v1.0_Windows_x64.exe'
$expected = (Get-Content -LiteralPath "$file.sha256" -TotalCount 1).Split(' ')[0]
(Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash -eq $expected
```

</details>

### 用一份示例镜像试试

1. 解压[示例包](https://github.com/print-yuhuan/Kaelo/releases/download/v1.0/Kaelo_v1.0_Sample.zip)，将 `Kaelo-FAT16.img` 拖入首页右侧的「磁盘镜像」区域。无需挂载镜像或删除真实文件。
2. 选择「快速扫描」。在结果中找到 **4 个文件**，预览色条图片，再勾选文件并恢复到空目录。
3. 再用「深度扫描」打开同一份镜像，可识别 **PNG、GIF 和 ZIP**。纯文本缺少可识别的文件结构，深度扫描会略过它。

示例包内含原文件的 `SHA256SUMS.txt`。两次扫描的文件名可能不同，可按[示例对照表](docs/guide.md#先用示例练习)核对内容。

## 如何选择扫描方式

| 使用场景 | 扫描方式 | 能找到什么 |
| :--- | :--- | :--- |
| 刚误删文件，想按原名查找 | **快速扫描** | 读取 NTFS、FAT16、FAT32、exFAT 的删除记录，尽量保留文件名。 |
| 删除记录丢失、分区已格式化，或使用整盘镜像 | **深度扫描** | 按连续文件结构识别 JPEG、PNG、GIF、WebP、WAV、PDF、ZIP、DOCX、XLSX、PPTX，以起始偏移命名。 |

快速扫描需要分区或从分区引导扇区开始的原始镜像。深度扫描可能找到现存文件或内嵌内容，无法重组碎片。详见[支持范围与限制](docs/guide.md#扫描能力和边界)。

## 找到文件后，先看内容

[![扫描结果，可按文件类型和可恢复性筛选，点击状态查看检测依据](docs/screenshots/results.png)](docs/screenshots/results.png)

**筛选 → 检测 → 预览 → 另存副本**

- 用 <kbd>Ctrl</kbd> + <kbd>F</kbd> 搜索文件名或扩展名，按类型缩小范围，再点击「检测当前结果」。点击状态标签可查看检测依据。
- 按 <kbd>Enter</kbd> 打开预览，用 <kbd>←</kbd> / <kbd>→</kbd> 切换文件，按 <kbd>Esc</kbd> 回到列表。可查看图片、PDF、文本、Office 正文和 ZIP 目录，也能试听 WAV。
- 点击「恢复所选文件」前核对勾选数量。筛选和「隐藏疑似清除」会保留勾选。保存后从「恢复记录」打开目录，检查实际副本。

| [逐页查看 PDF](docs/screenshots/pdf.png) | [查看全零数据的检测依据](docs/screenshots/zero.png) |
| :---: | :---: |
| [![PDF 文档预览](docs/screenshots/pdf.png)](docs/screenshots/pdf.png) | [![疑似清除文件的预览说明](docs/screenshots/zero.png)](docs/screenshots/zero.png) |

### 为什么能找到文件名，却看不到内容？

文件名和大小来自文件系统记录，内容所在的空间可能已被覆盖或清除。**疑似清除**表示检查到的字节均为零。对不超过 12 KiB 的文件，Kaelo 会检查全部内容。对更大的文件，会在开头、中间和末尾各读取 4 KiB。

仅凭抽样无法判断整份文件是否全为零，也无法确定是否由 TRIM 导致。即使能预览，仍需核对恢复副本的完整性。[查看全部检测状态](docs/guide.md#如何判断文件能否恢复) · [了解 TRIM 与启动权限](docs/guide.md#程序配置)

## 更多资料

| 想了解的内容 | 文档 |
| :--- | :--- |
| 使用与设置 | [恢复步骤](docs/guide.md#开始恢复) · [界面图例](docs/guide.md#控件和图例) · [快捷键](docs/guide.md#键盘操作) · [程序配置](docs/guide.md#程序配置) |
| 开发与验证 | [C++17 离线构建](docs/build.md#离线构建) · [验证范围](docs/build.md#验证范围) · [25 万条结果的性能测试](docs/performance.md) |
| 界面与依赖 | [EUI-NEO](third_party/EUI-NEO) · [源码与界面参考](docs/build.md#源码和界面参考) · [第三方许可](licenses) |

<p align="center"><sub>界面截图使用模拟分区和合成文件，演示结果不代表实际磁盘的恢复率。</sub></p>
