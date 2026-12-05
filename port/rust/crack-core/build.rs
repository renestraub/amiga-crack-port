//! Compiles the C music player of the Amiga version (port/core/cg_music.c, the same file vbcc builds for the 68000;
//! here with its callback output, CM_DIRECT 0) and the glue for src/music.rs.
fn main() {
    let core = std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("../../core");
    cc::Build::new()
        .file(core.join("cg_music.c"))
        .file("csrc/cm_glue.c")
        .include(&core)
        .flag_if_supported("-std=c99")
        .warnings(true)
        .compile("cgmusic");
    for f in ["cg_music.c", "cg_music.h", "cg_game.h"] {
        println!("cargo:rerun-if-changed={}", core.join(f).display());
    }
    println!("cargo:rerun-if-changed=csrc/cm_glue.c");
}
