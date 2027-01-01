"""The bonus bricks' symbols (v2, René 2026-12-20, items 37 / 38): 12 x 6 pixels per bonus type 9..18, '#' = colour 7 on
the light face (colour 3). Read by make_game.py (the game's tiles 13..22) and make_menu.py (the HOW TO PLAY page's
bonus bricks, v2 2026-12-27); bonus_tile() makes the 16 x 8 tile of both."""
BONUS_SYM = [
    ['..#......#..','.###....###.','..#......#..','..#......#..','............','..#......#..'],   # 9 laser: two shots
    ['...##..##...','..########..','..########..','...######...','....####....','.....##.....'],   # 10 extra life: heart
    ['..#......#..','.##......##.','############','############','.##......##.','..#......#..'],   # 11 enlarge: double arrow
    ['...######...','..########..','..##....##..','..##....##..','............','..##....##..'],   # 12 magnet: horseshoe
    ['....####....','...##..##...','...##..##...','...######...','...##..##...','...##..##...'],   # 13 auto paddle: A
    ['.#...##...#.','..#..##..#..','....####....','###.####.###','..#..##..#..','.#...##...#.'],   # 14 row clear: burst
    ['......#####.','..#.......#.','..##......#.','######....#.','..##......#.','..#...#####.'],   # 15 door: arrow into a doorway
    ['.....##.....','....####....','.##.####.##.','####.##.####','####....####','.##......##.'],   # 16 three balls (v2, René 2026-12-23: the same 4 x 4 balls as 17)
    ['............','..##....##..','.####..####.','.####..####.','..##....##..','............'],   # 17 one more ball: two balls (was the second paddle)
    ['...####.....','..######.##.','.###########','.#########..','..#.#..#.#..','............'],   # 18 slow ball: turtle (v2, René 2027-01-01)
]
for _sy in BONUS_SYM:
    assert len(_sy) == 6 and all(len(r) == 12 for r in _sy)


def bonus_tile(sy):
    """the 16 x 8 tile (colour numbers, row by row): edge 2 top / left, 7 bottom / right, face 3, the symbol in 7"""
    return [7 if r == 7 or c == 15 else 2 if r == 0 or c == 0 else 7 if 2 <= c < 14 and sy[r - 1][c - 2] == '#' else 3
            for r in range(8) for c in range(16)]
