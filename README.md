# Crate

![Crate playing an album from a sub-library](docs/screenshot.png)

Crate plays a folder of music. The folder you point it at is your library, and every folder inside it is a sub-library: picking one lists the audio directly in it, then everything in its own sub-libraries, depth first. Playing a track queues the rest of what the list shows, so picking an artist plays all their albums, and picking an album plays only that one.

- Plays mp3, flac, ogg, opus, m4a, aac, wav, aiff, wma, ape, wv, and more, through Qt Multimedia's FFmpeg backend.
- Picks up where you left off: the queue, the track and the place in it, and the library you had open come back on launch, paused.
- Long tracks (over 10 minutes: a recitation, an audiobook chapter, a mix) each keep their place: leave one partway and it starts there again the next time it plays, even after other tracks or a restart. One played to its end starts from the top.
- Reads each track's tags with `ffprobe` (part of ffmpeg): the list shows "Signal" by Aurora Lane rather than `03-signal.flac`, and albums play in their track order, disc by disc. Tags and lengths are read a few files at a time in the background, cached in `~/.cache/crate/tracks.tsv`, and read again only when a file changes.
- A library with libraries inside it opens on cards for them, with each one's cover (or its initials, on a color from the theme) above its tracks. Clicking a card opens it; its button plays it.
- Favorites: star a track or a whole library (F, the star, or its menu), and find them all under Favorites (Shift+F) at the top of the sidebar. Recently played (H) lists what played lately, newest first, with the libraries it came from.
- Sort the tracks by album order, title, length, or most recently added; the choice is remembered.
- Up Next (U) shows the queue. Any track or library can be queued to play next (Shift+A) or at the end (A); queued tracks can be removed (Delete) or jumped to (Enter).
- `/` searches the whole library, by title, artist, album or folder, with results grouped by the folder they're in.
- L, or clicking the playing track's cover or title, goes to it in the library.
- Right-click a track or library (or press Menu) to play it, queue it, open its folder in the file manager, or copy its path.
- Volume leveling with ReplayGain tags (and Opus's R128 ones), by track or by album (G). The next track is loaded before the playing one ends, so albums play through with no gap.
- Playback speed, from half to twice as fast ([ and ], or the speed button: 1×, 1.25×, 1.5×, 2×, 0.75×), kept between launches, and reported over MPRIS.
- Repeat a passage (B): press B where it starts and again where it ends, and it plays over and over, marked on the seek bar, until B lets it go. Shift+R sets how many times a passage, or a track on repeat, plays before moving on: no end, 2, 3, 5, 7 or 10.
- A sleep timer (T): 15, 30, 45 or 60 minutes, fading the music out, or the end of the current track.
- A mini player (Ctrl+M): just the cover, the track and the controls, in a small window.
- Full screen (F11, or the button in the bar): only what's playing, like a film's title card between black bars. The cover floats large and leans after the pointer, spread dark and soft behind everything, and the view takes its color from it. The name is set big beside it, with the progress, the controls, the time, and what plays next. A name that mixes a number, English and Arabic is set apart: the number small, the English large, the Arabic on its own line, and the same for the artist. U opens Up Next along the right, where a click plays any track. While the music plays and the pointer rests, the controls and the pointer fade, leaving a line of progress. ↑ / ↓ turn the volume, and Escape (or a double-click) goes back.
- Shows album art: a `cover`, `folder` or `front` picture beside the tracks (or in an `Artwork`, `Scans` or `Covers` folder), shared with an album's disc folders, or the picture inside the file. A library with no picture file takes the one inside its first track for its card and its page; `ffmpeg` takes these in the background, once each, into `~/.cache/crate/covers`.
- Natural order, so `2 Song` comes before `10 Song`. Hidden files are skipped, and folders with no audio anywhere below them (artwork, scans) stay out of the tree.
- Watches the library, so music copied in appears without a rescan, and joins the queue in its place when the queue was started from that library.
- Shows up as an MPRIS player, so the media keys, `playerctl`, and the Omarchy shell's media widget control it.
- Remembers the library folder, volume, shuffle, repeat, leveling, sort order, favorites and what played in `~/.config/crate/crate.conf`, and the session beside it in `session.json`.
- Follows the Omarchy theme, language and text size (`omarchy display text size`) live.

`crate ~/Music` opens a folder as the library from the command line.

## Shortcuts

| Keys | Action |
| --- | --- |
| Space | Play or pause |
| Play / Shuffle buttons | Play the whole selected library, in order or shuffled |
| Enter | Play the selected track, the whole selected library, or the selected track in Up Next |
| N / P | Next or previous track (P starts the track over after 3 seconds) |
| ← / → | Seek 5 seconds in the tracks; fold or unfold in the library tree |
| Shift ← / → | Seek 30 seconds |
| ↑ / ↓, PgUp / PgDn, Home / End | Move through the list |
| Tab | Move between the libraries, the tracks and Up Next |
| / or Ctrl+F | Search the whole library |
| Escape | Leave full screen, clear the search, or dismiss a message |
| L | Show the playing track in the library |
| U | Show or hide Up Next |
| A | Add the selected track or library to the queue |
| Shift+A | Play the selected track or library next |
| Delete | Remove the selected track from Up Next |
| F | Add the selected track or library to the favorites, or remove it |
| Shift+F | Show the favorites |
| H | Show what played lately |
| Menu or Shift+F10 | More actions for the selected row |
| S | Shuffle |
| R | Repeat: off, the library, or this track |
| Shift+R | How many times a track or passage repeats: no end, 2, 3, 5, 7 or 10 |
| B | Repeat a passage: mark where it starts, where it ends, then let it go |
| [ / ] | Slower or faster |
| G | Volume leveling: off, by track, or by album |
| T | Sleep timer: 15, 30, 45, 60 minutes, the end of this track, or off |
| + / − | Volume up or down |
| M | Mute |
| Ctrl+M | Mini player |
| F11 | Full screen: only what's playing (Escape leaves it) |
| U | In full screen, show or hide Up Next |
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

Needs Qt 6 (base, declarative, multimedia, svg, wayland), ffmpeg, CMake and a C++17 compiler, all part of Omarchy.
