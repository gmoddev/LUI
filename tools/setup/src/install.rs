use std::os::windows::{ffi::OsStringExt, process::CommandExt};
use std::ptr::null;
use std::{
    env, fs,
    io::{self, Read},
    path::{Path, PathBuf},
    process::{Command, Stdio},
    sync::{
        Arc,
        atomic::{AtomicBool, Ordering},
        mpsc::Sender,
    },
    thread,
    time::{Duration, Instant},
};
use windows_sys::Win32::{
    Security::Cryptography::*, System::SystemInformation::GetSystemDirectoryW,
};

pub type Result<T> = std::result::Result<T, String>;
pub type Cancel = Arc<AtomicBool>;
pub enum Event {
    Progress(u32, String),
    Done(Result<PathBuf>),
}
#[derive(Clone, Copy, PartialEq, Debug)]
pub enum Profile {
    Direct,
    Shared,
    Portable,
}
use Profile::*;

impl Profile {
    pub fn url(self) -> String {
        // Setup 6b shares the existing portable archive. SDK names and project pins stay at 6.
        let release = match self {
            Portable => "sdk-v0.1.0-preview.6",
            Direct | Shared => "sdk-v0.1.0-preview.6b",
        };
        format!(
            "https://github.com/gmoddev/LUI/releases/download/{release}/{}",
            self.zip()
        )
    }
    pub fn name(self) -> &'static str {
        match self {
            Direct => "LUI-0.1.0-preview.6-WindowsX64-Direct2D",
            Shared => "LUI-0.1.0-preview.6-WindowsX64-Shared",
            Portable => "LUI-0.1.0-preview.6-WindowsX64",
        }
    }
    pub fn size(self) -> u64 {
        match self {
            Direct => 13478591,
            Shared => 23550490,
            Portable => 80065474,
        }
    }
    fn digest(self) -> &'static str {
        match self {
            Direct => "438c6965efb675ebeb348ed2551b2ba0dc54745f63d6544bc0d4820fb21d109a",
            Shared => "2f457efbe680440033e302d66bda5f042785dfa9ac3b48b8bf78ef8f878fe8c2",
            Portable => "ad836a7b9db79c418a6bc3e3d5f5026512642c4950a25c879f2cab3e57f40f4b",
        }
    }
    pub fn zip(self) -> String {
        format!("{}.zip", self.name())
    }
    pub fn beside_setup(self) -> Option<PathBuf> {
        let path = env::current_exe().ok()?.parent()?.join(self.zip());
        path.is_file().then_some(path)
    }
}

pub fn system() -> Result<PathBuf> {
    let mut text = [0; 512];
    let n = unsafe { GetSystemDirectoryW(text.as_mut_ptr(), text.len() as u32) } as usize;
    if n == 0 || n >= text.len() {
        return Err("Cannot find the Windows system folder.".into());
    }
    Ok(std::ffi::OsString::from_wide(&text[..n]).into())
}
pub fn hidden(path: &Path) -> Command {
    let mut cmd = Command::new(path);
    cmd.creation_flags(0x08000000)
        .stdin(Stdio::null())
        .stdout(Stdio::null())
        .stderr(Stdio::null());
    cmd
}
fn check(cancel: &Cancel) -> Result<()> {
    if cancel.load(Ordering::Relaxed) {
        Err("Installation canceled.".into())
    } else {
        Ok(())
    }
}
fn run(cmd: &mut Command, cancel: &Cancel, timeout: u64, mut tick: impl FnMut()) -> Result<()> {
    let mut child = cmd.spawn().map_err(|e| e.to_string())?;
    let start = Instant::now();
    loop {
        match child.try_wait() {
            Ok(Some(s)) => {
                return if s.success() {
                    Ok(())
                } else {
                    Err(format!("Exit code {}", s.code().unwrap_or(-1)))
                };
            }
            Ok(None) if !cancel.load(Ordering::Relaxed) && start.elapsed().as_secs() < timeout => {
                tick();
                thread::sleep(Duration::from_millis(100));
            }
            _ => {
                let _ = child.kill();
                let _ = child.wait();
                check(cancel)?;
                return Err("The operation timed out.".into());
            }
        }
    }
}

pub fn has_winui() -> bool {
    let Ok(dir) = system() else { return false };
    let mut cmd = hidden(&dir.join(r"WindowsPowerShell\v1.0\powershell.exe"));
    cmd.current_dir(&dir).args(["-NoProfile","-NonInteractive","-Command",
        "if (Get-AppxPackage Microsoft.WindowsAppRuntime.1.8 | Where-Object { $_.PackageFamilyName -eq 'Microsoft.WindowsAppRuntime.1.8_8wekyb3d8bbwe' -and $_.Architecture -eq 'X64' -and [version]$_.Version -ge [version]'8000.946.1701.0' -and $_.Status -eq 'Ok' }) {exit 0} else {exit 1}"]);
    run(&mut cmd, &Cancel::default(), 12, || {}).is_ok()
}
pub fn has_net(root: &Path) -> bool {
    fs::read_dir(root.join("shared/Microsoft.NETCore.App"))
        .into_iter()
        .flatten()
        .flatten()
        .any(|item| {
            item.file_name()
                .to_string_lossy()
                .strip_prefix("10.0.")
                .is_some_and(|v| v.parse::<u32>().is_ok())
                && item.path().join("coreclr.dll").is_file()
        })
}

fn verify(path: &Path, profile: Profile) -> Result<()> {
    let mut bytes = Vec::new();
    fs::File::open(path)
        .and_then(|f| f.take(profile.size() + 1).read_to_end(&mut bytes))
        .map_err(|e| e.to_string())?;
    let mut hash = [0u8; 32];
    if bytes.len() as u64 != profile.size()
        || unsafe {
            BCryptHash(
                BCRYPT_SHA256_ALG_HANDLE,
                null(),
                0,
                bytes.as_ptr(),
                bytes.len() as u32,
                hash.as_mut_ptr(),
                32,
            )
        } != 0
        || hash.iter().map(|b| format!("{b:02x}")).collect::<String>() != profile.digest()
    {
        return Err("The archive does not match the expected SHA-256. Remove the damaged ZIP and download it again.".into());
    }
    Ok(())
}

struct Staging(PathBuf);
impl Drop for Staging {
    fn drop(&mut self) {
        let _ = fs::remove_dir_all(&self.0);
    }
}
fn io_error(e: io::Error) -> String {
    e.to_string()
}
pub fn install(
    profile: Profile,
    base: &Path,
    local: Option<PathBuf>,
    cancel: &Cancel,
    events: &Sender<Event>,
) -> Result<PathBuf> {
    let progress = |n, s: &str| {
        let _ = events.send(Event::Progress(n, s.into()));
    };
    let sys = system()?;
    if !base.is_absolute()
        || base.to_string_lossy().starts_with(r"\\")
        || base.as_os_str().len() > 130
    {
        return Err("Choose a shorter folder on a local drive.".into());
    }
    let target = base.join(profile.name());
    if target.try_exists().map_err(io_error)? {
        return Err(format!(
            "{} already exists. Choose another folder to keep your existing SDK intact.",
            target.display()
        ));
    }
    check(cancel)?;
    fs::create_dir_all(base).map_err(io_error)?;
    let stage = base.join(format!(
        ".lui-setup-{}-{}",
        std::process::id(),
        std::time::SystemTime::now()
            .duration_since(std::time::UNIX_EPOCH)
            .unwrap_or_default()
            .as_nanos()
    ));
    fs::create_dir(&stage).map_err(io_error)?;
    let stage = Staging(stage);
    let zip = stage.0.join("sdk.zip");
    if let Some(src) = local {
        progress(10, "Copying the local SDK archive…");
        if fs::metadata(&src).map_err(io_error)?.len() != profile.size() {
            return Err("Incorrect local ZIP size. Check the archive beside setup.".into());
        }
        fs::copy(src, &zip).map_err(io_error)?;
    } else {
        let url = profile.url();
        let mut cmd = hidden(&sys.join("curl.exe"));
        cmd.current_dir(&stage.0).args([
            "-q",
            "--fail",
            "--silent",
            "--location",
            "--proto",
            "=https",
            "--proto-redir",
            "=https",
            "--max-redirs",
            "6",
            "--retry",
            "2",
            "--connect-timeout",
            "15",
            "--max-time",
            "240",
            "--max-filesize",
            &profile.size().to_string(),
            "--output",
            "sdk.zip",
            &url,
        ]);
        run(&mut cmd, cancel, 300, || {
            let pct = fs::metadata(&zip)
                .map_or(0, |m| m.len() * 100 / profile.size())
                .min(100) as u32;
            progress(pct * 7 / 10, &format!("Downloading from GitHub… {pct}%"));
        })
        .map_err(|e| {
            format!(
                "Download failed. {e}\nCheck your connection or put {} beside this installer.",
                profile.zip()
            )
        })?;
    }
    check(cancel)?;
    progress(72, "Checking the download against its SHA-256…");
    // Deny writes and deletion between verification and extraction.
    use std::os::windows::fs::OpenOptionsExt;
    let guard = fs::OpenOptions::new()
        .read(true)
        .share_mode(1)
        .open(&zip)
        .map_err(io_error)?;
    verify(&zip, profile)?;
    check(cancel)?;
    progress(80, "Extracting the SDK…");
    run(
        hidden(&sys.join("tar.exe"))
            .current_dir(&stage.0)
            .args(["-xf", "sdk.zip"]),
        cancel,
        150,
        || {},
    )
    .map_err(|e| format!("Windows could not extract the SDK. {e}"))?;
    drop(guard);
    let source = stage.0.join(profile.name());
    progress(94, "Verifying SDK files with lui doctor…");
    run(hidden(&source.join("Cli/lui.exe")).current_dir(&source).env("DOTNET_DISABLE_GUI_ERRORS","1")
        .args(["doctor","--sdk",".","--format","json"]),cancel,90,||{})
        .map_err(|e|format!("The SDK did not pass its installation check. {e}\nCheck .NET 10 x64 or choose Portable."))?;
    check(cancel)?;
    // MoveFileW fails if another installer created the target during verification.
    use std::os::windows::ffi::OsStrExt;
    let wide = |p: &Path| p.as_os_str().encode_wide().chain([0]).collect::<Vec<_>>();
    if unsafe {
        windows_sys::Win32::Storage::FileSystem::MoveFileW(
            wide(&source).as_ptr(),
            wide(&target).as_ptr(),
        )
    } == 0
    {
        return Err(io_error(io::Error::last_os_error()));
    }
    progress(100, "Ready");
    Ok(target)
}
