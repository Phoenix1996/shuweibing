#![windows_subsystem = "windows"]

slint::include_modules!();

fn main() -> Result<(), slint::PlatformError> {
    let panel = PreviewPanel::new()?;
    panel.set_expanded(std::env::args().any(|arg| arg == "--expanded"));
    let weak = panel.as_weak();
    panel.on_apply_volume(move |client, input| {
        if let Some(panel) = weak.upgrade() {
            panel.set_status_title("窗口音量".into());
            match input.trim().parse::<u8>() {
                Ok(level) if level <= 100 => {
                    panel.set_status(format!("{client} · 音量设为 {level}%。").into());
                }
                _ => panel.set_status("请输入 0–100 之间的整数。".into()),
            }
        }
    });
    panel.run()
}
