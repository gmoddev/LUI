#![windows_subsystem = "windows"]
#![allow(non_snake_case)]
mod install;
#[cfg(test)]
mod tests;
use install::{
    Cancel, Event,
    Profile::{self, *},
};
use std::{
    env,
    ffi::OsString,
    mem::{size_of, zeroed},
    os::windows::ffi::{OsStrExt, OsStringExt},
    path::{Path, PathBuf},
    ptr::{null, null_mut},
    sync::{
        atomic::Ordering,
        mpsc::{Receiver, channel},
    },
    thread,
};
use windows_sys::Win32::{
    Foundation::*,
    System::Com::*,
    UI::{Controls::*, Shell::*, WindowsAndMessaging::*},
};

const TITLE: &str = "LUI Setup  ·  Preview.6b";
const ENGINE: &str = "https://github.com/gmoddev/gargantuan";
const NET: &str = "https://dotnet.microsoft.com/en-us/download/dotnet/10.0";
const WINDOWS: &str = "https://learn.microsoft.com/en-us/windows/apps/windows-app-sdk/downloads";
const NEXT: i32 = 100;
const BACK: i32 = 101;
const CHANGE: i32 = 102;

fn Wide(s: &str) -> Vec<u16> {
    s.encode_utf16().chain([0]).collect()
}
fn Text(buf: &[u16]) -> PathBuf {
    OsString::from_wide(&buf[..buf.iter().position(|&v| v == 0).unwrap_or(buf.len())]).into()
}
fn Folder(id: u32) -> Option<PathBuf> {
    let mut buf = [0u16; 260];
    (unsafe { SHGetFolderPathW(null_mut(), id as i32, null_mut(), 0, buf.as_mut_ptr()) } == 0)
        .then(|| Text(&buf))
}
fn Browse() -> Option<PathBuf> {
    let title = Wide("Choose a parent folder for the versioned LUI SDK");
    let mut name = [0u16; 260];
    let mut path = [0u16; 260];
    unsafe {
        let mut info: BROWSEINFOW = zeroed();
        info.pszDisplayName = name.as_mut_ptr();
        info.lpszTitle = title.as_ptr();
        info.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE | BIF_EDITBOX;
        let pidl = SHBrowseForFolderW(&info);
        if pidl.is_null() {
            return None;
        }
        let ok = SHGetPathFromIDListW(pidl, path.as_mut_ptr());
        CoTaskMemFree(pidl.cast());
        (ok != 0).then(|| Text(&path))
    }
}
fn Open(path: &Path) {
    let file: Vec<u16> = path.as_os_str().encode_wide().chain([0]).collect();
    unsafe {
        ShellExecuteW(
            null_mut(),
            Wide("open").as_ptr(),
            file.as_ptr(),
            null(),
            null(),
            SW_SHOWNORMAL,
        );
    }
}

struct Progress {
    rx: Receiver<Event>,
    cancel: Cancel,
    result: Option<install::Result<PathBuf>>,
}
unsafe extern "system" fn Callback(
    hwnd: HWND,
    msg: u32,
    button: usize,
    _: isize,
    data: isize,
) -> i32 {
    unsafe {
        if msg as i32 == TDN_HYPERLINK_CLICKED {
            Open(Path::new(ENGINE));
            return 0;
        }
        if data == 0 {
            return 0;
        }
        let p = data as *mut Progress;
        match msg as i32 {
            TDN_BUTTON_CLICKED if button == IDCANCEL as usize && (*p).result.is_none() => {
                (*p).cancel.store(true, Ordering::Relaxed);
                SendMessageW(
                    hwnd,
                    TDM_SET_ELEMENT_TEXT as u32,
                    TDE_CONTENT as usize,
                    Wide("Canceling and cleaning up…").as_ptr() as isize,
                );
                return 1;
            }
            TDN_TIMER if (*p).result.is_none() => {
                while let Ok(event) = (*p).rx.try_recv() {
                    match event {
                        Event::Progress(n, text) => {
                            if !(*p).cancel.load(Ordering::Relaxed) {
                                SendMessageW(hwnd, TDM_SET_PROGRESS_BAR_POS as u32, n as usize, 0);
                                SendMessageW(
                                    hwnd,
                                    TDM_SET_ELEMENT_TEXT as u32,
                                    TDE_CONTENT as usize,
                                    Wide(&text).as_ptr() as isize,
                                );
                            }
                        }
                        Event::Done(result) => {
                            (*p).result = Some(result);
                            SendMessageW(hwnd, TDM_CLICK_BUTTON as u32, IDCANCEL as usize, 0);
                            break;
                        }
                    }
                }
            }
            _ => {}
        }
    }
    0
}

// TaskDialog copies none of its strings. Own every backing buffer for the whole modal call.
fn Page(
    heading: &str,
    body: &str,
    buttons: &[(i32, &str)],
    links: bool,
    footer: &str,
    progress: Option<&mut Progress>,
) -> i32 {
    let title = Wide(TITLE);
    let head = Wide(heading);
    let text = Wide(body);
    let note = Wide(footer);
    let labels: Vec<_> = buttons.iter().map(|b| Wide(b.1)).collect();
    let choices: Vec<_> = buttons
        .iter()
        .zip(&labels)
        .map(|(b, s)| TASKDIALOG_BUTTON {
            nButtonID: b.0,
            pszButtonText: s.as_ptr(),
        })
        .collect();
    unsafe {
        let mut config: TASKDIALOGCONFIG = zeroed();
        config.cbSize = size_of::<TASKDIALOGCONFIG>() as u32;
        config.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_CAN_BE_MINIMIZED;
        config.dwCommonButtons = if buttons.iter().any(|b| b.0 == IDOK) {
            0
        } else {
            TDCBF_CANCEL_BUTTON
        };
        if links {
            config.dwFlags |= TDF_USE_COMMAND_LINKS
        }
        if !footer.is_empty() {
            config.pszFooter = note.as_ptr();
            if footer.contains("<a ") {
                config.dwFlags |= TDF_ENABLE_HYPERLINKS
            }
        }
        if let Some(state) = progress {
            config.dwFlags |= TDF_SHOW_PROGRESS_BAR | TDF_CALLBACK_TIMER;
            config.lpCallbackData = state as *mut Progress as isize;
        }
        config.pszWindowTitle = title.as_ptr();
        config.pszMainInstruction = head.as_ptr();
        config.pszContent = text.as_ptr();
        config.cButtons = choices.len() as u32;
        config.pButtons = choices.as_ptr();
        config.pfCallback = Some(Callback);
        config.cxWidth = 304;
        let mut selected = 0;
        if TaskDialogIndirect(&config, &mut selected, null_mut(), null_mut()) < 0 {
            MessageBoxW(
                null_mut(),
                Wide("Windows could not open the setup dialog.").as_ptr(),
                title.as_ptr(),
                MB_ICONERROR,
            );
            return IDCANCEL;
        }
        selected
    }
}
fn Ready(profile: Profile) -> bool {
    if profile == Portable {
        return true;
    }
    loop {
        let dotnet = env::var_os("DOTNET_ROOT_X64")
            .or_else(|| env::var_os("DOTNET_ROOT"))
            .map(PathBuf::from)
            .or_else(|| Folder(CSIDL_PROGRAM_FILES).map(|p| p.join("dotnet")));
        let (message, url) = if !dotnet.as_deref().is_some_and(install::has_net) {
            (
                "The CLI and preview tools use the .NET 10 x64 Runtime. Install it from Microsoft, then choose Check again.",
                NET,
            )
        } else if profile == Shared && !install::has_winui() {
            (
                "This option needs the x64 Windows App Runtime 1.8 (8000.946.1701.0 or later). Install it from Microsoft, then choose Check again.",
                WINDOWS,
            )
        } else {
            return true;
        };
        match Page(
            "One more component is needed",
            message,
            &[
                (NEXT, "Open Microsoft downloads"),
                (CHANGE, "Check again"),
                (BACK, "Back"),
            ],
            false,
            "Choose Portable to skip separate runtime installation.",
            None,
        ) {
            NEXT => Open(Path::new(url)),
            CHANGE => continue,
            _ => return false,
        }
    }
}
fn Wizard() {
    let mut args = env::args_os().skip(1);
    let mut base = match (args.next(), args.next(), args.next()) {
        (None, None, None) => match Folder(CSIDL_LOCAL_APPDATA) {
            Some(path) => path.join("LUI").join("SDKs"),
            None => match Browse() {
                Some(path) => path,
                None => return,
            },
        },
        (Some(flag), Some(path), None) if flag == "--directory" => PathBuf::from(path),
        _ => {
            Page(
                "Usage",
                "LUI-Setup.exe [--directory <parent folder>]",
                &[(IDOK, "Close")],
                false,
                "",
                None,
            );
            return;
        }
    };
    'choose: loop {
        let profile = match Page(
            "Choose your Windows SDK",
            "Preview.6b setup  ·  Windows x64\nEach edition includes the Preview.6 SDK, CLI, examples and VS Code extension.",
            &[
                (
                    110,
                    "Direct2D   ·   12.9 MiB\nSmall native apps and headless tools. Requires .NET 10 for the CLI. Limited desktop controls.",
                ),
                (
                    111,
                    "Shared WinUI   ·   22.5 MiB\nFull desktop controls. Uses .NET 10 and Windows App Runtime 1.8 already installed on this PC.",
                ),
                (
                    112,
                    "Portable   ·   76.4 MiB\nWinUI with both runtimes included. No separate runtime install.",
                ),
            ],
            true,
            "Unsigned preview. Setup checks the SHA-256 before extracting.",
            None,
        ) {
            110 => Direct,
            111 => Shared,
            112 => Portable,
            _ => return,
        };
        if !Ready(profile) {
            continue;
        }
        loop {
            let local = profile.beside_setup();
            let source = if local.is_some() {
                "Use the ZIP beside this installer"
            } else {
                "Download from github.com/gmoddev/LUI"
            };
            let location = base.join(profile.name());
            let body = format!(
                "{source}\n\n{}\n\nSetup creates a new folder and leaves other SDKs and PATH unchanged.",
                location.display()
            );
            match Page(
                "Install LUI here?",
                &body,
                &[
                    (NEXT, "Install"),
                    (CHANGE, "Change folder…"),
                    (BACK, "Back"),
                ],
                false,
                "Install for your Windows account only.",
                None,
            ) {
                CHANGE => {
                    if let Some(path) = Browse() {
                        base = path
                    }
                    continue;
                }
                BACK => continue 'choose,
                NEXT => {}
                _ => return,
            }
            let (tx, rx) = channel();
            let cancel = Cancel::default();
            let signal = cancel.clone();
            let path = base.clone();
            let worker = thread::spawn(move || {
                let result = install::install(profile, &path, local, &signal, &tx);
                let _ = tx.send(Event::Done(result));
            });
            let mut progress = Progress {
                rx,
                cancel,
                result: None,
            };
            Page(
                "Installing LUI Preview.6",
                "Preparing the installation…",
                &[],
                false,
                "",
                Some(&mut progress),
            );
            if progress.result.is_none() {
                progress.cancel.store(true, Ordering::Relaxed);
            }
            let _ = worker.join();
            match progress.result {
                Some(Ok(folder)) => {
                    let body = format!(
                        "{}\n\nYou can delete this installer now.\n\nTo get started, open a terminal in the SDK folder and run:\n.\\lui.cmd new Hello\n.\\lui.cmd run Hello\\lui.json",
                        folder.display()
                    );
                    let footer = format!(
                        "While you’re here, check out <a href=\"{ENGINE}\">Gargantuan</a>, a Roblox-inspired game engine that uses Luau."
                    );
                    if Page(
                        "LUI is installed",
                        &body,
                        &[(IDOK, "Finish"), (CHANGE, "Open SDK folder")],
                        false,
                        &footer,
                        None,
                    ) == CHANGE
                    {
                        Open(&folder)
                    }
                    return;
                }
                Some(Err(error)) if !progress.cancel.load(Ordering::Relaxed) => {
                    match Page(
                        "Couldn’t install LUI",
                        &error,
                        &[(NEXT, "Try again"), (BACK, "Choose SDK")],
                        false,
                        "",
                        None,
                    ) {
                        NEXT => continue,
                        BACK => continue 'choose,
                        _ => return,
                    }
                }
                _ => return,
            }
        }
    }
}
fn main() {
    unsafe {
        let initialized = CoInitializeEx(null(), COINIT_APARTMENTTHREADED as u32) >= 0;
        Wizard();
        if initialized {
            CoUninitialize()
        }
    }
}
