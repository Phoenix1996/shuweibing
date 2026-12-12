#![windows_subsystem = "windows"]

use std::{
    cell::RefCell,
    fmt::Write as _,
    io::{self, BufRead, BufReader, Write},
    process::{Command, Stdio},
    rc::Rc,
    thread,
};

use slint::{CloseRequestResponse, ModelRc, SharedString, VecModel, Weak};

slint::include_modules!();

#[link(name = "user32")]
unsafe extern "system" {
    fn AllowSetForegroundWindow(process_id: u32) -> i32;
}

fn encode(value: &str) -> String {
    let mut output = String::new();
    for code in value.encode_utf16() {
        let _ = write!(output, "{code:04x}");
    }
    output
}

fn decode(value: &str) -> Option<SharedString> {
    if value.len() % 4 != 0 {
        return None;
    }
    let codes: Option<Vec<u16>> = value.as_bytes().chunks_exact(4)
        .map(|code| u16::from_str_radix(std::str::from_utf8(code).ok()?, 16).ok())
        .collect();
    Some(String::from_utf16(&codes?).ok()?.into())
}

type Pipe = Rc<RefCell<Option<Box<dyn Write>>>>;

fn send(input: &Pipe, line: &str) -> bool {
    let mut slot = input.borrow_mut();
    slot.as_mut().is_some_and(|pipe| {
        pipe.write_all(line.as_bytes()).and_then(|()| pipe.write_all(b"\n"))
            .and_then(|()| pipe.flush()).is_ok()
    })
}

fn send_settings(panel: &PreviewPanel, input: &Pipe) {
    let values = [
        panel.get_game_path(), panel.get_count(), panel.get_delay(),
        panel.get_client_width(), panel.get_client_height(), panel.get_opacity_percent(), panel.get_filter(),
    ];
    let mut command = String::from("settings");
    for value in values {
        command.push('\t');
        command.push_str(&encode(&value));
    }
    let _ = write!(command, "\t{}\t{}", u8::from(panel.get_locked()), panel.get_monitor_index());
    send(input, &command);
}

fn read_host(output: impl std::io::Read, window: Weak<PreviewPanel>) {
    let mut rows = Vec::new();
    let mut stopping = false;
    for line in BufReader::new(output).lines().map_while(Result::ok) {
        let fields: Vec<_> = line.split('\t').collect();
        match fields.as_slice() {
            ["ROWS"] => rows.clear(),
            ["ROW", key, title, state, size, volume, selected] => {
                if let (Some(title), Some(state), Some(size), Some(volume)) =
                    (decode(title), decode(state), decode(size), decode(volume))
                {
                    rows.push(Client {
                        key: (*key).into(), title, state, size, volume, selected: *selected == "1",
                    });
                }
            }
            ["END"] => {
                let snapshot = std::mem::take(&mut rows);
                let _ = window.upgrade_in_event_loop(move |panel| {
                    panel.set_clients(ModelRc::new(VecModel::from(snapshot)));
                });
            }
            ["SETTINGS", path, count, delay, width, height, opacity, filter, locked, admin, monitor, names @ ..] => {
                let values: Option<Vec<_>> = [path, count, delay, width, height, opacity, filter]
                    .into_iter().map(|value| decode(value)).collect();
                let Some(values) = values else { continue };
                let names: Vec<_> = names.iter().filter_map(|value| decode(value)).collect();
                let locked = *locked == "1";
                let admin = *admin == "1";
                let monitor = monitor.parse().unwrap_or(0);
                let _ = window.upgrade_in_event_loop(move |panel| {
                    panel.set_game_ready(false);
                    panel.set_game_path(values[0].clone());
                    panel.set_count(values[1].clone());
                    panel.set_delay(values[2].clone());
                    panel.set_client_width(values[3].clone());
                    panel.set_client_height(values[4].clone());
                    panel.set_opacity_percent(values[5].clone());
                    panel.set_filter(values[6].clone());
                    panel.set_locked(locked);
                    panel.set_administrator(admin);
                    panel.set_monitors(ModelRc::new(VecModel::from(names)));
                    panel.set_monitor_index(monitor);
                });
            }
            ["PATH", checked_path, ready] => {
                let Some(checked_path) = decode(checked_path) else { continue };
                let ready = *ready == "1";
                let _ = window.upgrade_in_event_loop(move |panel| {
                    if panel.get_game_path() == checked_path {
                        panel.set_game_ready(ready);
                    }
                });
            }
            ["BOSS", label] => {
                if let Some(label) = decode(label) {
                    let _ = window.upgrade_in_event_loop(move |panel| panel.set_boss_label(label));
                }
            }
            ["SYNC"] => {
                let _ = window.upgrade_in_event_loop(|panel| panel.invoke_save_on_park());
            }
            ["THEME", night] => {
                let dark = *night == "1";
                let _ = window.upgrade_in_event_loop(move |panel| panel.set_night(dark));
            }
            ["MINI", state] => {
                let mini = *state == "1";
                let _ = window.upgrade_in_event_loop(move |panel| panel.set_mini(mini));
            }
            ["MODE", fill, name] => {
                let fill = *fill == "1";
                if let Some(name) = decode(name) {
                    let _ = window.upgrade_in_event_loop(move |panel| {
                        panel.set_fill(fill);
                        panel.set_profile(name);
                    });
                }
            }
            ["LAUNCH", label] => {
                if let Some(label) = decode(label) {
                    let _ = window.upgrade_in_event_loop(move |panel| panel.set_launch_label(label));
                }
            }
            ["STATUS", message] => {
                if let Some(message) = decode(message) {
                    let _ = window.upgrade_in_event_loop(move |panel| {
                        let has = |terms: &[&str]| terms.iter().any(|term| message.contains(*term));
                        panel.set_tone(if has(&["失败","无法","错误","超时","不足","未通过"]) { 2 }
                            else if has(&["请","未找到","取消","未选","部分","没有","已关闭或"]) { 1 }
                            else if has(&["完成","成功","就绪","已"]) { 3 } else { 0 });
                        panel.set_status(message);
                    });
                }
            }
            ["HIDE"] => {
                let _ = window.upgrade_in_event_loop(|panel| { let _ = panel.hide(); });
            }
            ["PARK"] => {
                stopping = true;
                let _ = window.upgrade_in_event_loop(|panel| {
                    panel.invoke_save_on_park();
                    let _ = slint::quit_event_loop();
                });
                break;
            }
            ["SHOW", ..] => {
                let _ = window.upgrade_in_event_loop(|panel| { let _ = panel.show(); });
            }
            ["QUIT"] => {
                stopping = true;
                let _ = window.upgrade_in_event_loop(|_| { let _ = slint::quit_event_loop(); });
            }
            _ => {}
        }
    }
    if !stopping {
        let _ = window.upgrade_in_event_loop(|panel| {
            panel.set_status("窗口管理核心没有连接。请确认核心文件与程序在同一目录，并退出其他鼠卫兵实例。".into());
            let _ = panel.show();
        });
    }
}

fn start_manager(wait_host: Option<u32>, expanded: bool) -> io::Result<()> {
    let core = std::env::current_exe()?.with_file_name("鼠卫兵核心.exe");
    let mut command = Command::new(core);
    command.arg("--slint-manager");
    if expanded {
        command.arg("--expanded");
    }
    if let Some(pid) = wait_host {
        command.arg("--wait-parent").arg(pid.to_string());
    }
    command.stdin(Stdio::null()).stdout(Stdio::null()).stderr(Stdio::null()).spawn().map(|_| ())
}

fn main() -> Result<(), slint::PlatformError> {
    let args: Vec<_> = std::env::args().skip(1).collect();
    let expanded = args.iter().any(|arg| arg == "--expanded");
    let is_panel = args.iter().any(|arg| arg == "--slint-panel");
    let host_pid = args.windows(2)
        .find(|args| args[0] == "--host-pid")
        .and_then(|args| args[1].parse::<u32>().ok())
        .filter(|&pid| pid != 0);
    let wait_host = args.windows(2)
        .find(|args| args[0] == "--wait-host")
        .and_then(|args| args[1].parse().ok());
    if !is_panel && start_manager(wait_host, expanded).is_ok() {
        return Ok(());
    }
    let panel = PreviewPanel::new()?;
    panel.set_expanded(expanded);
    let input: Pipe = Rc::new(RefCell::new(is_panel.then(|| Box::new(io::stdout()) as Box<dyn Write>)));
    if is_panel {
        let window = panel.as_weak();
        thread::spawn(move || read_host(io::stdin(), window));
    } else {
        panel.set_status("找不到窗口管理核心。请从同一个目录运行两份程序。".into());
    }

    let window = panel.as_weak();
    let pipe = input.clone();
    let validation = slint::Timer::default();
    panel.on_validate_game_path(move || {
        let window = window.clone();
        let pipe = pipe.clone();
        validation.start(slint::TimerMode::SingleShot, std::time::Duration::from_millis(240), move || {
            if let Some(panel) = window.upgrade() {
                send(&pipe, &format!("path-check\t{}", encode(&panel.get_game_path())));
            }
        });
    });
    let window = panel.as_weak();
    let pipe = input.clone();
    panel.on_command(move |command| {
        if let Some(panel) = window.upgrade() {
            if let Some(pid) = host_pid.filter(|_| command.starts_with("row\t") || matches!(command.as_str(),
                "tools" | "next" | "profiles" | "admin" | "help" | "browse" | "scan" | "launch" | "close" | "boss-settings")) {
                // The visible panel received the click. Its core owns the native dialogs.
                unsafe { AllowSetForegroundWindow(pid) };
            }
            send_settings(&panel, &pipe);
            if !send(&pipe, &command) {
                panel.set_status("窗口管理核心没有连接。".into());
            }
        }
    });
    let pipe = input.clone();
    panel.on_expand(move |expanded| {
        send(&pipe, if expanded { "details\t1" } else { "details\t0" });
    });
    let pipe = input.clone();
    panel.on_select_client(move |key, checked| {
        send(&pipe, &format!("select\t{key}\t{}", u8::from(checked)));
    });
    let window = panel.as_weak();
    let pipe = input.clone();
    panel.on_apply_volume(move |key, level| {
        if let Some(panel) = window.upgrade() {
            match level.trim().parse::<u8>() {
                Ok(level) if level <= 100 => { send(&pipe, &format!("volume\t{key}\t{level}")); }
                _ => panel.set_status("请输入 0–100 之间的整数。".into()),
            }
        }
    });
    let window = panel.as_weak();
    panel.on_sync_size(move |from_width| {
        if let Some(panel) = window.upgrade().filter(|panel| panel.get_locked()) {
            if from_width {
                if let Ok(width) = panel.get_client_width().parse::<u32>() {
                    if (160..=7680).contains(&width) {
                        panel.set_client_height((width * 9).div_ceil(16).to_string().into());
                    }
                }
            } else if let Ok(height) = panel.get_client_height().parse::<u32>() {
                if (90..=4320).contains(&height) {
                    panel.set_client_width((height * 16 / 9).to_string().into());
                }
            }
        }
    });
    let window = panel.as_weak();
    let pipe = input.clone();
    panel.on_save_on_park(move || {
        if let Some(panel) = window.upgrade() {
            send_settings(&panel, &pipe);
        }
    });
    let window = panel.as_weak();
    let pipe = input.clone();
    panel.window().on_close_requested(move || {
        if let Some(panel) = window.upgrade() {
            send_settings(&panel, &pipe);
        }
        send(&pipe, "exit");
        let _ = slint::quit_event_loop();
        CloseRequestResponse::HideWindow
    });
    panel.show()?;
    if is_panel {
        send(&input, "ready");
    }
    slint::run_event_loop_until_quit()
}
