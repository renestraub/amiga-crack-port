//! Compiles the C core (port/core: the game screen cg_game.c, its software renderer cg_render.c, the music player
//! cg_music.c with its callback output; the same files vbcc builds for the Amiga) and the glue for src/game.rs and
//! src/music.rs.
fn main() {
    let core = std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("../../core");
    cc::Build::new()
        .file(core.join("cg_game.c"))
        .file(core.join("cg_render.c"))
        .file(core.join("cg_music.c"))
        .file("csrc/glue.c")
        .include(&core)
        .flag_if_supported("-std=c99")
        .warnings(true)
        .compile("cgcore");
    for f in ["cg_game.c", "cg_game.h", "cg_render.c", "cg_render.h", "cg_music.c", "cg_music.h"] {
        println!("cargo:rerun-if-changed={}", core.join(f).display());
    }
    println!("cargo:rerun-if-changed=csrc/glue.c");
}
