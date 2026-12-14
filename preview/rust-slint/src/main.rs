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

// Keep non-client hit testing on the window thread, independent of Slint pointer capture.
thread_local! { static SUBPAGE: std::cell::Cell<bool> = const { std::cell::Cell::new(false) }; }
type Subclass = unsafe extern "system" fn(isize,u32,usize,isize,usize,usize) -> isize;

#[link(name = "comctl32")]
unsafe extern "system" {
    fn SetWindowSubclass(w: isize, proc: Subclass, id: usize, data: usize) -> i32;
    fn RemoveWindowSubclass(w: isize, proc: Subclass, id: usize) -> i32;
    fn DefSubclassProc(w: isize, msg: u32, wp: usize, lp: isize) -> isize;
}
#[link(name = "user32")]
unsafe extern "system" {
    fn GetWindowLongW(w: isize, index: i32) -> i32;
    fn SetWindowLongW(w: isize, index: i32, value: i32) -> i32;
    fn SetWindowPos(w: isize, after: isize, x: i32, y: i32, cx: i32, cy: i32, flags: u32) -> i32;
    fn SystemParametersInfoW(action: u32, param: u32, value: *mut i32, flags: u32) -> i32;
    fn GetClientRect(w: isize, rect: *mut i32) -> i32;
    fn ScreenToClient(w: isize, pt: *mut i32) -> i32;
    fn SetWindowRgn(w: isize, region: isize, repaint: i32) -> i32;
}
#[link(name = "gdi32")]
unsafe extern "system" {
    fn CreateRoundRectRgn(x: i32, y: i32, right: i32, bottom: i32, dx: i32, dy: i32) -> isize;
    fn DeleteObject(obj: isize) -> i32;
}

fn round_panel(w: isize) {
    unsafe {
        let mut rect = [0; 4];
        if GetClientRect(w, rect.as_mut_ptr()) == 0 { return; }
        let [_, _, width, height] = rect;
        if width <= 0 || height <= 0 { return; }
        // Fixed logical widths in panel.slint give the actual rendering scale.
        let logical = if height * 2 < width { 400 } else { PANEL_WIDTH };
        let diameter = (24 * width + logical / 2) / logical;
        let region = CreateRoundRectRgn(0, 0, width + 1, height + 1, diameter, diameter);
        if region != 0 && SetWindowRgn(w, region, 1) == 0 {
            DeleteObject(region); // On success the system owns it.
        }
    }
}

// Keep the logical width and title hit areas in sync with PreviewPanel.
const PANEL_WIDTH: i32 = 600;
const GWL_STYLE: i32 = -16;
const WS_CAPTION: i32 = 0x00c00000;
#[repr(C)]
struct StyleChange { old: u32, new: u32 }

unsafe extern "system" fn panel_proc(w: isize, msg: u32, wp: usize, lp: isize, id: usize, _: usize) -> isize {
    unsafe {
        // Winit can restore WS_CAPTION on activation or when toggling always-on-top.
        // Preserve native dragging without letting Windows paint a second title bar.
        if msg == 0x7c && wp as i32 == GWL_STYLE && lp != 0 { // WM_STYLECHANGING
            let result = DefSubclassProc(w, msg, wp, lp);
            (*(lp as *mut StyleChange)).new &= !(WS_CAPTION as u32);
            return result;
        }
        if msg == 0x85 { return 0; } // WM_NCPAINT
        if msg == 0x86 { return DefSubclassProc(w, msg, wp, -1); } // WM_NCACTIVATE without painting
        if msg == 0x84 { // WM_NCHITTEST
            let mut pos = [lp as i16 as i32, (lp >> 16) as i16 as i32];
            let mut rect = [0; 4];
            if ScreenToClient(w, pos.as_mut_ptr()) != 0 && GetClientRect(w, rect.as_mut_ptr()) != 0
                && pos[0] >= 0 && pos[0] < rect[2] && pos[1] >= 0 && pos[1] < rect[3] {
                let mini = rect[3] * 2 < rect[2];
                let logical = if mini { 400 } else { PANEL_WIDTH };
                let x = pos[0] * logical / rect[2];
                let y = pos[1] * logical / rect[2];
                // Keep the profile picker, Back and window buttons in the client area.
                let drag = if mini { y >= 56 || y < 8 }
                    else if SUBPAGE.get() { y < 14 || (y < 60 && x < 410) }
                    else { y < 13 || (y < 61 && (x < 157 || (246..331).contains(&x))) };
                if drag { return 2; } // HTCAPTION
            }
        }
        if msg == 0x82 { RemoveWindowSubclass(w, panel_proc, id); } // WM_NCDESTROY
        let result = DefSubclassProc(w, msg, wp, lp);
        if msg == 5 && wp != 1 { round_panel(w); } // WM_SIZE, except minimized
        result
    }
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
            ["ROWS"] => { rows.clear(); }
            ["ROW", key, title, state, size, volume, selected, icon @ ..] => {
                let icon_buffer = if let Some(data) = icon.first().filter(|s| s.len() == 24 * 24 * 8 && s.is_ascii()) {
                    let mut pixels = slint::SharedPixelBuffer::<slint::Rgba8Pixel>::new(24, 24);
                    for (i, byte) in pixels.make_mut_bytes().iter_mut().enumerate() {
                        *byte = u8::from_str_radix(&data[i*2..i*2+2], 16).unwrap_or(0);
                    }
                    // Image creation happens on the event thread below.
                    Some(pixels)
                } else {
                    None
                };
                if let (Some(title), Some(state), Some(size), Some(volume)) =
                    (decode(title), decode(state), decode(size), decode(volume))
                {
                    rows.push((
                        SharedString::from(*key), title, state, size, volume, *selected == "1", icon_buffer,
                    ));
                }
            }
            ["END"] => {
                let snapshot = std::mem::take(&mut rows);
                let _ = window.upgrade_in_event_loop(move |panel| {
                    let clients: Vec<_> = snapshot.into_iter().map(|(key,title,state,size,volume,selected,pixels)| {
                        let badge = pixels.map(slint::Image::from_rgba8_premultiplied).unwrap_or_default();
                        Client { key,title,state,size,volume,selected,badge }
                    }).collect();
                    panel.set_clients(ModelRc::new(VecModel::from(clients)));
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
            ["SLOTS", names @ ..] => {
                let names: Vec<_> = names.iter().filter_map(|n| decode(n)).collect();
                let _ = window.upgrade_in_event_loop(move |panel| panel.set_slots(ModelRc::new(VecModel::from(names))));
            }
            ["PREFS", theme, flags] => {
                let theme = theme.parse().unwrap_or(0);
                let flags = flags.parse().unwrap_or(0);
                let _ = window.upgrade_in_event_loop(move |panel| {
                    panel.set_theme_id(theme);
                    panel.set_flags(flags);
                });
            }
            ["OPTIONS", value] => {
                if let Some(value) = decode(value) {
                    let _ = window.upgrade_in_event_loop(move |panel| panel.set_switches(value));
                }
            }
            ["THEME", night] => {
                let blue = *night == "3";
                let _ = window.upgrade_in_event_loop(move |panel| panel.set_blue(blue));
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
    let mut motion = 1;
    unsafe { SystemParametersInfoW(0x1042, 0, &mut motion, 0); } // SPI_GETCLIENTAREAANIMATION
    panel.set_version(env!("CARGO_PKG_VERSION").into());
    panel.set_motion(motion != 0);
    panel.on_subpage(|open| SUBPAGE.set(open));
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
            if let Some(pid) = host_pid.filter(|_| command.contains(':') || command.starts_with("row\t") || matches!(command.as_str(),
                "tools" | "next" | "profiles" | "admin" | "help" | "updates" | "project" | "browse" | "scan" | "launch" | "close" | "boss-settings")) {
                // The visible panel received the click. Its core owns the native dialogs.
                unsafe { AllowSetForegroundWindow(pid) };
            }
            if !command.starts_with("peek") && command != "unpeek" { send_settings(&panel, &pipe); }
            if command == "exit" && !is_panel {
                let _ = slint::quit_event_loop();
                return;
            }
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
    let selected_panel = panel.as_weak();
    panel.on_select_client(move |key, checked| {
        use slint::Model;
        if let Some(panel) = selected_panel.upgrade() {
            let model = panel.get_clients();
            for i in 0..model.row_count() {
                if let Some(mut row) = model.row_data(i).filter(|r| r.key == key) {
                    row.selected = checked;
                    model.set_row_data(i, row);
                    break;
                }
            }
        }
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
    let weak = panel.as_weak();
    slint::Timer::single_shot(std::time::Duration::from_millis(35), move || attach_panel(weak, 40));
    if is_panel {
        send(&input, "ready");
    }
    slint::run_event_loop_until_quit()
}

// Winit may defer creating the native window until the first event-loop iteration.
fn attach_panel(weak: Weak<PreviewPanel>, attempts: u8) {
    let Some(panel) = weak.upgrade() else { return; };
    use raw_window_handle::{HasWindowHandle, RawWindowHandle};
    if let Ok(handle) = panel.window().window_handle().window_handle() {
        if let RawWindowHandle::Win32(win) = handle.as_raw() {
            let hwnd = win.hwnd.get();
            unsafe {
                if SetWindowSubclass(hwnd, panel_proc, 1, 0) != 0 {
                    let style = GetWindowLongW(hwnd, GWL_STYLE);
                    if style & WS_CAPTION != 0 {
                        SetWindowLongW(hwnd, GWL_STYLE, style & !WS_CAPTION);
                        // SWP_FRAMECHANGED without moving, resizing, activating or reordering.
                        SetWindowPos(hwnd, 0, 0, 0, 0, 0, 0x37);
                    }
                    round_panel(hwnd);
                    return;
                }
            }
        }
    }
    if attempts > 0 {
        slint::Timer::single_shot(std::time::Duration::from_millis(25),
            move || attach_panel(weak, attempts - 1));
    }
}
