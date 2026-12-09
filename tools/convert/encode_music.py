#!/usr/bin/env python3
"""The music as MP3 in converted/sound, for the HTML pages (the C core apps play converted/bin/Music.bin with their
own player, port/core/cg_music.c): song A (intro 2) and song B (menu, hall of fame), rendered by the original player
in a 68000 emulator (render_music.py, machine68k) and encoded with ffmpeg.

    converted/sound/music_songA.mp3, music_songB.mp3
    converted/sound/music.sha256     hash of what they were made from (Music.bin, render_music.py, the song settings)

Every encoding gives a different file, so the MP3s are made again only when that hash changes; otherwise nothing
is written and `make converted` stays reproducible. Needs ffmpeg (brew install ffmpeg) only then.

    .buildtools/venv/bin/python -I tools/convert/encode_music.py           write (if the music changed)
    .buildtools/venv/bin/python -I tools/convert/encode_music.py --check   the MP3s belong to the current music"""
import hashlib, importlib.util, os, shutil, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
MUSIC, RENDER = f'{ROOT}/converted/bin/Music.bin', f'{ROOT}/tools/convert/render_music.py'
OUT = f'{ROOT}/converted/sound'
STAMP = f'{OUT}/music.sha256'
SONGS = {'music_songA': ('A', '96k'), 'music_songB': ('B', '64k')}   # file: (song, bit rate)


def music_hash():
    return hashlib.sha256(open(MUSIC, 'rb').read() + open(RENDER, 'rb').read().replace(b'\r\n', b'\n')
                          + repr(SONGS).encode()).hexdigest()


def up_to_date():
    have = open(STAMP).read().strip() if os.path.exists(STAMP) else ''
    return have == music_hash() and all(os.path.exists(f'{OUT}/{n}.mp3') for n in SONGS)


def write():
    if up_to_date():
        print('converted/sound: the music MP3s are up to date'); return
    if not shutil.which('ffmpeg'): sys.exit('the music changed: encoding it needs ffmpeg (brew install ffmpeg)')
    if importlib.util.find_spec('machine68k') is None: sys.exit('the music changed: rendering it needs machine68k (tools/requirements.txt)')
    work = f'{ROOT}/build/work/audio'
    os.makedirs(work, exist_ok=True); os.makedirs(OUT, exist_ok=True)
    for n, (song, rate) in SONGS.items():
        wav, mp3 = f'{work}/{n}.wav', f'{work}/{n}.mp3'
        subprocess.run([sys.executable, '-I', RENDER, MUSIC, wav, '20000', song], check=True)
        subprocess.run(['ffmpeg', '-loglevel', 'error', '-y', '-i', wav, '-b:a', rate, '-ac', '2', mp3], check=True)
        shutil.copyfile(mp3, f'{OUT}/{n}.mp3')
    open(STAMP, 'w').write(music_hash() + '\n')
    print('converted/sound: music MP3s rendered and encoded')


if __name__ == '__main__':
    if '--check' in sys.argv:
        ok = up_to_date()
        print('the music MP3s belong to Music.bin' if ok else 'the music MP3s are missing or older than Music.bin / render_music.py')
        sys.exit(0 if ok else 1)
    write()
