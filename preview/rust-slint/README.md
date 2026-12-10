# 鼠卫兵 Rust / Slint 试用版

这是鼠卫兵新版界面的 Rust 实现。启动区、窗口操作、列表、权限和状态区采用同一套边距与控件高度。操作图标使用 Windows 的 Segoe Fluent Icons，应用继续显示项目原有小鼠图标。

Rust 界面和现有 Win32 窗口管理核心通过匿名管道连接。启动、周三补齐、窗口选择、尺寸、排列、隐藏、显示、透明度、逐行音量、静音和确认后的正常关闭都由核心执行。正常退出会通知核心恢复其隐藏的窗口。试用版读取现有老板键设置，快捷键配置入口仍在原版。试用版需要手动替换两份程序，正式自动更新仍由原版的发布流程提供。

试用版使用 Slint 软件渲染。宽、高输入框为 96 × 38 逻辑像素。按钮支持单击执行和键盘操作。

面板使用同一只小鼠的 256 像素图，原始图和 Win32 应用图标仍保留。点击「后台」或最小化会退出界面进程，窗口管理、老板键和进行中的启动任务由托盘核心继续处理。双击托盘图标会重新打开面板。点面板右上角关闭或从托盘退出会退出鼠卫兵。

在本目录执行 `cargo build --locked --release`，将生成的程序命名为 `鼠卫兵.exe`。用项目的 `src/build.ps1 -Zig … -Output …` 构建 `鼠卫兵核心.exe`，放在同一目录。从 `鼠卫兵.exe` 启动，`--expanded` 参数可直接打开窗口列表。原版与试用版共用一个运行锁，切换前请退出原有管理面板。

`test-host.py` 可以验证协议和真实 Win32 行为。依次传入核心程序、内置 `dpi-probe.exe` 测试程序、临时测试目录。它只操作自身创建的合成窗口。

## 字体

`fonts/` 中的 Mok Guard UI 是从 Noto Sans SC 裁剪并重新命名的 SIL OFL 1.1 字体。包含常规和半粗两种字重，各自只保留预览文案及数字输入用字。路径与窗口标题使用系统字体来显示外部文字。应用没有复制本机安装的字体。

源字体见 [Google Fonts 的 Noto Sans SC](https://github.com/google/fonts/tree/main/ofl/notosanssc)，许可见 [OFL.txt](fonts/OFL.txt)。更新文案后，可使用装有 fontTools 的 Python 执行 `python subset-font.py path/to/NotoSansSC-Variable.ttf` 重新生成并检查字符覆盖。
