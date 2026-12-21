fn main() {
    let manifest = std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("setup.manifest");
    println!("cargo:rerun-if-changed=setup.manifest");
    println!("cargo:rustc-link-arg=/MANIFEST:EMBED");
    println!("cargo:rustc-link-arg=/MANIFESTINPUT:{}", manifest.display());
}
