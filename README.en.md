<div align="center">

# Plasma 6 Desktop Lyrics

**Native synchronized lyrics widget for KDE Plasma 6 (C++20 · Qt 6 · Kirigami)**

Maintained personal fork (`yachiyo` branch) based on [swim233/plasma-lyrics](https://github.com/swim233/plasma-lyrics)

[![Plasma](https://img.shields.io/badge/KDE_Plasma-6-1D99F3?style=flat-square&logo=kde&logoColor=white)](https://kde.org/plasma-desktop/)
[![Qt](https://img.shields.io/badge/Qt-6.6+-41CD52?style=flat-square&logo=qt&logoColor=white)](https://www.qt.io/)
[![C++](https://img.shields.io/badge/C%2B%2B-20-00599C?style=flat-square&logo=c%2B%2B&logoColor=white)](https://isocpp.org/)
[![License](https://img.shields.io/badge/License-GPL--2.0--only-blue?style=flat-square)](LICENSE)

[简体中文](README.md) · [Highlights](#highlights) · [Build & Install](#build--install) · [Providers](#providers) · [Docs](docs/README.md) · [Changelog](CHANGELOG.md)

</div>

## Highlights

- **Desktop & Panel dual form**: One widget with independent appearance settings for desktop and panel; set a panel to *Windows Go Below* to keep lyrics visible alongside fullscreen windows.
- **Word-by-word animation, duets & next-line preview**: Per-word color stepping, damped-spring lift, glow, star/dot particles, and optional simulated timing. Supports main-vocal-first timelines, concurrent dual-line desktop duets (with configurable progressive hiding when height is tight), and a compact word-by-word background vocal strip, alongside a blurred next line with configurable lead-in clipped inside the plate.
- **Light/dark themes & unified colors**: Automatic light/dark appearance switching following the Plasma theme; secondary lyrics support translation, romanization, or both together with independent font and color; word-by-word colors follow the main text color by default with an opt-in override.
- **10 built-in providers with word-by-word priority**: Consumes structured player MPRIS lyrics (such as Yunting's `yunting:lyrics`) and Enhanced LRC directly, plus local files, anonymous NetEase EAPI YRC, AMLL TTML DB, QQ Music, Kugou, Soda Music (`qishui`), Kuwo, PetitLyrics, and Deezer.
- **Per-song controls & overrides**: Context menu for per-song preferred provider, forced re-search, and ±0.5 s per-track offset layered on top of global offset; identical translations are deduplicated automatically; drop `.lrc` files into `overrides/` to replace any track.

## Build & Install

### Dependencies

CMake 3.24+, Ninja, a C++20 compiler, Qt 6 (≥ 6.6, including Declarative and the SQLite driver), KDE Frameworks 6 (ECM, KI18n, Kirigami, KSvg, KDeclarative), Plasma 6 (`libplasma`), `gettext`, `zlib`, and `fontconfig`.

### Build from source

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build
sudo cmake --install build
```

Toggle components with `-DBUILD_DAEMON=OFF`, `-DBUILD_PLASMOID=OFF`, or `-DBUILD_IMPORT_WAYLYRICS=OFF`. All providers are compiled unconditionally and toggled in settings.

### Enable service & add widget

```sh
systemctl --user enable --now plasma-lyricsd.service
```

Right-click the desktop or panel → *Add or Manage Widgets…* → drag in **Desktop Lyrics**.

## Providers

Providers are tried in the configured order. With *Prefer word-by-word lyrics* enabled (default), a line-level hit is displayed immediately while the resolver continues searching downstream providers for word timings.

| Provider | Word-timed | Translation / Romanization | Notes |
| --- | :---: | :---: | --- |
| `mpris` | Yes | Yes | Reads `yunting:lyrics` structured JSON first, then `xesam:asText` (Enhanced LRC / LRC) |
| `local` | — | Bilingual LRC | Checks sidecar `.lrc` next to local audio, then scans the configured lyrics folder |
| `netease` | Yes | Both | Anonymous desktop EAPI `/eapi/song/lyric/v1` (YRC + LRC fallback) |
| `amll` | Yes | Translation | Cached local metadata index + on-demand TTML fetch (CC0 index) |
| `qq` | Yes | Both | QRC decryption and parser |
| `kugou` | Yes | Both | KRC decryption and parser |
| `qishui` | Yes | Translation | Anonymous search and word-level parser |
| `kuwo` | Yes | — | LRCX word-level parser |
| `petitlyrics` | Yes | — | Japanese catalog supplement |
| `deezer` | Yes | — | Western catalog supplement |

## Configuration & Data Paths

| Path | Purpose |
| --- | --- |
| `~/.config/plasma-lyrics/plasma-lyricsd.ini` | Daemon settings (provider order, platform filter, proxy, debug logging) |
| `~/.local/share/plasma-lyrics/lyrics.db` | SQLite cache, per-track provider preference, per-track and global offsets |
| `~/.local/share/plasma-lyrics/lyrics/` | Default searchable local lyrics directory |
| `~/.local/share/plasma-lyrics/overrides/` | Manual `.lrc` override files (`<provider>:<track-id>.lrc`) |
| `$XDG_RUNTIME_DIR/plasma-lyricsd/state.json` | Atomic full-track lyrics snapshot published by the daemon |

## Diagnostics & Documentation

```sh
plasma-lyricsd --explain "Title" "Artist"          # Reproduce matching offline
journalctl --user -u plasma-lyricsd.service -f     # Follow daemon logs
```

See [docs/README.md](docs/README.md) for architecture notes, snapshot/storage contracts, development checks, and upstream sync workflow (written in Chinese).

## License

Modified from [swim233/plasma-lyrics](https://github.com/swim233/plasma-lyrics), licensed under [GPL-2.0-only](LICENSE).
