use super::*;
use std::fs;

#[test]
fn refuses_corrupt_local_file_and_leaves_no_dest() {
    let path = env::temp_dir().join(format!("LUI-Test-{}", std::process::id()));
    fs::create_dir(&path).unwrap();
    let file = path.join("bad.zip");
    fs::File::create_new(&file)
        .unwrap()
        .set_len(Direct.size())
        .unwrap();
    let (send, _recv) = channel();
    let error =
        install::install(Direct, &path, Some(file.clone()), &Cancel::default(), &send).unwrap_err();
    assert!(error.contains("SHA-256"), "{error}");
    assert_eq!(fs::read_dir(&path).unwrap().count(), 1);
    fs::remove_file(file).unwrap();
    let cancel = Cancel::default();
    cancel.store(true, Ordering::Relaxed);
    assert!(
        install::install(Direct, &path, None, &cancel, &send)
            .unwrap_err()
            .contains("canceled")
    );
    let previous = path.join(Direct.name());
    fs::create_dir(&previous).unwrap();
    let sentinel = previous.join("user");
    fs::write(&sentinel, "keep").unwrap();
    assert!(
        install::install(Direct, &path, None, &Cancel::default(), &send)
            .unwrap_err()
            .contains("already exists")
    );
    assert_eq!(fs::read_to_string(&sentinel).unwrap(), "keep");
    fs::remove_file(sentinel).unwrap();
    fs::remove_dir(previous).unwrap();
    fs::remove_dir(path).unwrap();
}

#[test]
fn installer_release_routes() {
    for profile in [Direct, Shared] {
        assert!(
            profile
                .url()
                .contains("/sdk-v0.1.0-preview.6b/LUI-0.1.0-preview.6-WindowsX64-")
        );
    }
    assert!(
        Portable
            .url()
            .ends_with("/sdk-v0.1.0-preview.6/LUI-0.1.0-preview.6-WindowsX64.zip")
    );
}

#[test]
fn download_portable() {
    let Some(base) = env::var_os("LUI_SETUP_NETWORK_TEST") else {
        return;
    };
    let (send, _recv) = channel();
    let folder =
        install::install(Portable, Path::new(&base), None, &Cancel::default(), &send).unwrap();
    assert!(folder.join("Cli/Lui.WinUI.exe").is_file());
}
