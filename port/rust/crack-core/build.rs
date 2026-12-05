//! Compiles the C core (port/core: the game screen cg_game.c, its software renderer cg_render.c, the music player
//! cg_music.c with its callback output; the same files vbcc builds for the Amiga) and the glue for src/game.rs and
//! src/music.rs.
fn main() {
    let core = std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("../../core");
    cc::Build::new()
        .file(core.join("cg_game.c"))
        .file(core.join("cg_render.c"))
        .file(core.join("cg_menu.c"))
        .file(core.join("cg_intro1.c"))
        .file(core.join("cg_intro1_render.c"))
        .file(core.join("cg_topaz.c"))
        .file(core.join("cg_intro2.c"))
        .file(core.join("cg_intro2_render.c"))
        .file(core.join("cg_hiscore.c"))
        .file(core.join("cg_hiscore_render.c"))
        .file(core.join("cg_coconut.c"))
        .file(core.join("cg_coconut_render.c"))
        .file(core.join("cg_mixer.c"))
        .file(core.join("cg_flow.c"))
        .file(core.join("cg_menu_render.c"))
        .file(core.join("cg_music.c"))
        .file("csrc/glue.c")
        .include(&core)
        .flag_if_supported("-std=c99")
        .flag_if_supported("-ffp-contract=off") // no fused multiply-add: the same floating point results as Rust
        .warnings(true)
        .compile("cgcore");
    for f in ["cg_game.c", "cg_game.h", "cg_render.c", "cg_render.h", "cg_menu.c", "cg_menu.h", "cg_intro1.c", "cg_intro1.h", "cg_intro1_render.c", "cg_intro1_render.h", "cg_topaz.c", "cg_topaz.h", "cg_intro2.c", "cg_intro2.h", "cg_intro2_render.c", "cg_intro2_render.h", "cg_hiscore.c", "cg_hiscore.h", "cg_hiscore_render.c", "cg_hiscore_render.h", "cg_coconut.c", "cg_coconut.h", "cg_coconut_render.c", "cg_coconut_render.h", "cg_mixer.c", "cg_mixer.h", "cg_flow.c", "cg_flow.h", "cg_menu_render.c", "cg_menu_render.h", "cg_music.c", "cg_music.h"] {
        println!("cargo:rerun-if-changed={}", core.join(f).display());
    }
    println!("cargo:rerun-if-changed=csrc/glue.c");
}
