# Crate

![Crate playing an album from a sub-library](docs/screenshot.png)

Crate plays a folder of music. The folder you point it at is your library, and every folder inside it is a sub-library: picking one lists the audio directly in it, then everything in its own sub-libraries, depth first. Playing a track queues the rest of what the list shows, so picking an artist plays all their albums, and picking an album plays only that one.

- Plays mp3, flac, ogg, opus, m4a, aac, wav, aiff, wma, ape, wv, and more, through Qt Multimedia's FFmpeg backend.
- Shows album art: a `cover`, `folder` or `front` picture beside the tracks (or in an `Artwork`, `Scans` or `Covers` folder), shared with an album's disc folders, or the picture inside the file. Each library shows its cover over a blur of it, and the bar shows the playing track's.
- Shows how long each track is, and each library in all, measured with `ffprobe` (part of ffmpeg) a few files at a time in the background, starting with the library on screen. Lengths are cached in `~/.cache/crate/durations.tsv` and measured again only when a file changes.
- Natural order, so `2 Song` comes before `10 Song`. Hidden files are skipped, and folders with no audio anywhere below them (artwork, scans) stay out of the tree.
- Watches the library, so music copied in appears without a rescan.
- Shows up as an MPRIS player, so the media keys, `playerctl`, and the Omarchy shell's media widget control it.
- Remembers the library folder, volume, shuffle and repeat in `~/.config/crate/crate.conf`.
- Follows the Omarchy theme and language live.

`crate ~/Music` opens a folder as the library from the command line.

## Shortcuts

| Keys | Action |
| --- | --- |
| Space | Play or pause |
| Play / Shuffle buttons | Play the whole selected library, in order or shuffled |
| Enter | Play the selected track, or the whole selected library |
| N / P | Next or previous track (P starts the track over after 3 seconds) |
| ← / → | Seek 5 seconds in the tracks; fold or unfold in the library tree |
| Shift ← / → | Seek 30 seconds |
| ↑ / ↓, PgUp / PgDn, Home / End | Move through the list |
| Tab | Switch between the libraries and the tracks |
| / or Ctrl+F | Search this library (every word must match the name or its folders) |
| Escape | Clear the search, or dismiss a message |
| S | Shuffle |
| R | Repeat: off, the library, or this track |
| + / − | Volume up or down |
| M | Mute |
| O | Choose the library folder |
| F5 | Look for new music |
| ? or F1 | Show the shortcuts |
| Q | Quit |

## Building

```sh
bin/build                              # cmake into build/
bin/test                               # build, then run the tests offscreen
cmake --install build --prefix ~/.local  # put it in the app launcher
```

Needs Qt 6 (base, declarative, multimedia, svg, wayland), CMake and a C++17 compiler, all part of Omarchy.
