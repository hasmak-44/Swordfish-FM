<p align="center">
  <img src="logo.jpg" width="250" alt="Swordfish-FM Logo" />
</p>

![Swordfish FM Banner](banner.jpg)

# Swordfish FM

For the development history, confirmed decisions, known limitations and recovery
instructions if the conversation is lost, read
[Project history and recovery guide](PROJECT-HISTORY.md).

> **Swordfish Portable v0.0.5 RC1 — latest release (release candidate)**
>
> Restores mouse-wheel scrolling in the file panels, adds icon-size choices to
> the toolbar context menus, keeps the toolbar groups packed after size
> changes, makes file-pane zoom finer, and adds independent Ctrl+wheel zoom for
> Tree/Places and the main toolbars (View → Zoom). Includes portable ZIP,
> tar.gz and `.deb` packages for amd64, i386, armhf and arm64.
> [0.0.4](https://github.com/hasmak-44/Swordfish-FM/releases/tag/swordfish-0.0.4)
> remains available as the previous stable release.
>
> 0.0.2 makes Swordfish fully independent of an installed Xfe: its automount
> helper is now `swf-automount`, so it can no longer overwrite or stop Xfe's
> `xfe-automount`, and Swordfish no longer reads Xfe's settings. Everyday use
> is unchanged from 0.0.1, the first stable release, which brought on-demand
> Network discovery, a Devices list with Eject/Unmount buttons, safe
> unmounting, inline rename and the sidebar/view redesign.
> 
> About the name **SwordFish**, The original XFE file manager is known for its speed and versatility, ad I am a life long avid angler, I wanted to choose a name that reflects both the ethos of XFE, and combine with my hobby, Swordfish is one of the fastest and most agile top ocean predators, hence the name ;}
> 
> I hope **SwordFish-FM** will live up to expectations and satisfies your needs.

## 🙏 Credits & Acknowledgments

Swordfish FM development and modifications by **Hassanein Makhlouf (hasmak-44)**,
with AI-assisted development.

Swordfish FM is based on **Xfe (X File Explorer)** — a lightweight file manager for X11.

- **Original Author & Maintainer of Xfe:** [Roland Baudin (roland65)](https://github.com/roland65/xfe)
- **Based on:** X Win Commander by Maxim Baranov
- **Homepage:** http://roland65.free.fr/xfe/

All credit for the original Xfe codebase goes to Roland. Swordfish FM is a modern continuation / fork inspired by his work.

Existing copyright notices and GPL licence terms remain applicable.
For project communications and bug reports, please use
[GitHub Issues](https://github.com/hasmak-44/Swordfish-FM/issues).

## 📜 License

This project is based on Xfe, which is licensed under the **GNU General Public License v2.0 (GPLv2)**.

- Original Xfe License: GPLv2
- Swordfish FM will maintain GPLv2 compatibility.

See [COPYING](COPYING) for full details..
Copyright (C) Roland Baudin and contributors.

> If **XFE** is the root, **Swordfish FM** aims to be the evolution.

## Native regression tests

After `./configure` and `make`, run `tests/run-all.sh` as a normal user.
See the [test guide](tests/README.md) for dependencies, individual checks,
debug and release builds, and optional fixtures.

## Portable Linux release

A portable Linux build lets you run Swordfish without installing it into the
system. It supports amd64 (x86_64), i386, armhf and arm64 Linux.

### Download and run Swordfish

The portable ZIP runs without a system-wide install. Choose the asset matching
your architecture from the [Swordfish 0.0.5 RC1 release](https://github.com/hasmak-44/Swordfish-FM/releases/tag/swordfish-0.0.5-rc1).

1. Download **Swordfish-Portable-0.0.5-rc1-amd64.zip** for 64-bit x86, or the
   corresponding `i386`, `armhf`, or `arm64` ZIP under **Assets**.
   Your browser downloads the ZIP using its normal download settings.
2. Extract the ZIP to the place where you want to keep Swordfish. The ZIP
   contains the complete `Swordfish-Portable-0.0.5-rc1-amd64` folder. **Extract the whole
   folder; do not move files out of it. Keep the folder together.**
3. If you are upgrading, first extract into a **new folder** and keep your
   working copy until the new one works. Back up `portable-data` before transferring settings.
   To update an existing copy, copy the contents of the extracted folder
   into your existing Swordfish folder. If asked, choose to replace the
   existing app files. Your settings and customizations in `portable-data`
   stay in place. To keep an older version too, extract the new folder
   somewhere different; both versions can be run side by side.
4. To start Swordfish, open the extracted Swordfish folder and double-click
   `AppRun`. If Linux asks, choose **Run**. You can also open a terminal in
   that folder and run `./AppRun`, or create a desktop launcher whose command
   points to the `AppRun` file in your Swordfish folder.

The portable build is not a system-wide installation.

#### Which download should I choose?

| Asset | Purpose |
| --- | --- |
| **Swordfish-Portable-0.0.5-rc1-amd64.zip** | **Recommended for 64-bit x86.** Release-candidate bundle built against Debian 10 / glibc 2.28. Choose the matching architecture suffix for other systems. |
| Swordfish-Portable-0.0.5-rc1-`<arch>`.tar.gz | The same portable bundle in tar.gz format. |
| `swordfish-portable_0.0.5.rc1-1_<arch>.deb` | Installer for a user-owned portable copy. Package upgrades replace the app copy; removing the package deletes it and its `portable-data`. Back up first. |
| Swordfish-FM-0.0.5-rc1-source.tar.gz | Source code, not a ready-to-run application. |

Use `Swordfish-0.0.5-rc1-SHA256SUMS` to verify the downloads.
You need only one portable package.

For technical details or to build it yourself, see
[portable/README.md](portable/README.md).
