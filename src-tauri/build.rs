fn main() {
    println!("cargo:rerun-if-changed=../engine/CMakeLists.txt");
    println!("cargo:rerun-if-changed=../engine/include");
    println!("cargo:rerun-if-changed=../engine/src");

    let dst = cmake::Config::new("../engine").build();
    let lib_dir = dst.join("lib");

    println!("cargo:rustc-link-search=native={}", lib_dir.display());
    println!("cargo:rustc-link-lib=dylib=vtuber_core");
    println!("cargo:rustc-link-arg=-Wl,-rpath,{}", lib_dir.display());

    tauri_build::build()
}
