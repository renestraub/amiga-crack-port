#!/usr/bin/env python3
"""The texts of the macOS app's About window (port/desktop/macos_about.m; Crack -> About crack):
Contents/Resources/About.plist. Called by port/scripts/macos_app.sh:
    python3 -I tools/assets/make_mac_credits.py OUT.plist
    credits   [label, names] rows: the credits of the menu's ABOUT page (tools/assets/make_menu.py, ABOUT: keep the
              two in step)
    note      the copyright note below them (README.md, License: the MIT License covers the port, not the original game)
    license   LICENSE as it is, the paragraphs unwrapped (the MIT License asks for its notice in every copy; the button
              "License" shows it)
Standard library only (macos_app.sh runs it with the system python3)."""
import os, plistlib, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
CREDITS = [['Programming', 'R. Straub, Ch. Haller, Ch. Weber'],
           ['Graphics', 'O. Petermann, R. Straub'],
           ['Music', 'H. Melcher'],
           ['Sound', 'W. Trumler'],
           ['Levels', 'Reto Straub, René Straub'],
           ['Pictures', 'Joseph Smit (1836–1929)']]
NOTE = ('Amiga original © 1988–95 René Straub and the contributors above.\n'
        "The port is free software under the MIT License; the original game's graphics, sounds, music and levels "
        'are not.')


def main():
    with open(f'{ROOT}/LICENSE', encoding='utf-8') as f:
        blocks = f.read().strip().split('\n\n')
    licence = '\n\n'.join(' '.join(b.split()) for b in blocks)
    with open(sys.argv[1], 'wb') as f:
        plistlib.dump({'credits': CREDITS, 'note': NOTE, 'license': licence}, f)


main()
