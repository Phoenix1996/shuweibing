# 鼠卫兵 Rust / Slint 预览

这是鼠卫兵新版界面的 Rust 实现。启动区、窗口操作、列表、权限和状态区采用同一套边距与控件高度。操作图标使用 Windows 的 Segoe Fluent Icons，应用继续显示项目原有小鼠图标。

当前预览使用示例客户端，所有操作只更新预览自身的状态，便于检查布局和行内音量编辑。它尚未接入正式版的游戏进程、音频、托盘和更新功能。

用 Rust 工具链在本目录执行 `cargo build --locked --release`。可执行文件加 `--expanded` 参数可直接打开窗口列表。

## 字体

`fonts/` 中的 Mok Guard UI 是从 Noto Sans SC 裁剪并重新命名的 SIL OFL 1.1 字体。包含常规和半粗两种字重，各自只保留预览文案及数字输入用字。路径与窗口标题使用系统字体来显示外部文字。应用没有复制本机安装的字体。

源字体见 [Google Fonts 的 Noto Sans SC](https://github.com/google/fonts/tree/main/ofl/notosanssc)，许可见 [OFL.txt](fonts/OFL.txt)。更新文案后，可使用装有 fontTools 的 Python 执行 `python subset-font.py path/to/NotoSansSC-Variable.ttf` 重新生成并检查字符覆盖。
