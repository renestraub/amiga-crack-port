//! Hires Topaz-8 glyphs for the copyright lines of the intros (`FONT` in `port/templates/intro1_template.html`;
//! read pixel-exact from the Amiga screenshot, '-', '5', 'R', 'é', 'u' hand-drawn in the same style).

fn glyph(c: char) -> Option<[u8; 8]> {
    Some(match c {
        '©' => [126, 129, 157, 177, 177, 157, 129, 126],
        ' ' => [0; 8],
        '1' => [24, 56, 24, 24, 24, 24, 126, 0],
        '9' => [60, 102, 102, 62, 6, 12, 56, 0],
        '8' => [60, 102, 102, 60, 102, 102, 60, 0],
        'b' => [224, 96, 108, 118, 102, 102, 60, 0],
        'y' => [0, 0, 102, 102, 102, 60, 24, 112],
        'L' => [240, 96, 96, 96, 98, 102, 254, 0],
        'I' => [126, 24, 24, 24, 24, 24, 126, 0],
        'N' => [198, 230, 246, 222, 206, 198, 198, 0],
        'E' => [254, 102, 96, 120, 96, 102, 254, 0],
        'S' => [60, 102, 112, 56, 14, 102, 60, 0],
        'w' => [0, 0, 99, 107, 107, 54, 54, 0],
        'i' => [24, 0, 56, 24, 24, 24, 60, 0],
        't' => [8, 24, 62, 24, 24, 26, 12, 0],
        'z' => [0, 0, 126, 76, 24, 50, 126, 0],
        'e' => [0, 0, 60, 102, 126, 96, 60, 0],
        'r' => [0, 0, 236, 118, 102, 96, 240, 0],
        'l' => [56, 24, 24, 24, 24, 24, 60, 0],
        'a' => [0, 0, 60, 6, 30, 102, 59, 0],
        'n' => [0, 0, 124, 102, 102, 102, 102, 0],
        'd' => [14, 6, 54, 110, 102, 102, 59, 0],
        '-' => [0, 0, 0, 126, 0, 0, 0, 0],
        '5' => [126, 96, 124, 6, 6, 102, 60, 0],
        'R' => [252, 102, 102, 124, 108, 102, 230, 0],
        'é' => [12, 24, 60, 102, 126, 96, 60, 0],
        'u' => [0, 0, 102, 102, 102, 102, 59, 0],
        _ => return None,
    })
}

/// Draw `text` into a hires buffer (`w` pixels per line) at (x0, y0); glyph row r uses colour `grad[r]` (copper gradient).
pub fn draw(out: &mut [u32], w: usize, x0: usize, y0: usize, text: &str, grad: &[u32]) {
    for (i, ch) in text.chars().enumerate() {
        let Some(g) = glyph(ch) else { continue };
        for (r, &bits) in g.iter().enumerate() {
            for c in 0..8 {
                if (bits >> (7 - c)) & 1 != 0 {
                    let o = (y0 + r) * w + x0 + i * 8 + c;
                    if o < out.len() {
                        out[o] = grad[r];
                    }
                }
            }
        }
    }
}
