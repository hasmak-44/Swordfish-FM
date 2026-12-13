# S0 tool results (leads, not findings)

Baseline `69b03c20`. Everything here is a **lead** for the named stage to
confirm by reading the code. Line numbers are at the baseline.

## Environment and reproduction

- Clean copy: `git archive 69b03c20 | tar -x -C /tmp/audit-s0/src`.
- Extra packages installed in the setup Codespace (laughing-spoon):
  `clang-tidy` (18.1.3), `bear` (3.1.3), `libudisks2-dev`, `pkexec`,
  `libpolkit-gobject-1-dev`, `libnotify-dev`. Without the last four,
  `configure` silently disables the automounter, so `automount/` would not
  be compiled or checked.
- **PATH must put `/usr/bin` before `/opt/conda/bin`.** The Codespace's
  conda `msgfmt` lacks polkit ITS rules, so building
  `org.swordfish.root.policy` fails with "cannot locate ITS rules". The system
  `/usr/bin/msgfmt` works. This is an environment issue, not a code defect;
  S14 should still decide whether `configure` should check for the ITS rules.
- Tools: GCC 13.3.0, Cppcheck 2.13.0, clang-tidy 18.1.3.

## Default build (shipped flags `-O2 -Wall`)

- `./autogen.sh && ./configure && make -j4`: success, **0 warnings**.

## Warnings-max build

Flags: `-O2 -g -Wall -Wextra -Wshadow -Wformat=2 -Wcast-qual
-Wnull-dereference -Wduplicated-cond -Wlogical-op -Wuseless-cast
-Wno-unused-parameter` (C: `-Wall -Wextra`). Build succeeds. 1003 unique
warnings; 294 are inside FOX's own headers (`FXObject.h`, `fxdefs.h`) and
are ignored. The 637 project warnings are listed per file in
[gcc-warnings-extra.txt](gcc-warnings-extra.txt) (paths relative to the repo).

| Warning | Count | Assessment |
|---|---:|---|
| `-Wshadow` | 519 | 467 shadow a member (mostly FOX member names such as `error`, `width`); 47 shadow a previous local, 3 a parameter, 2 a global. Locals/parameters are the risky ones. |
| `-Wcast-qual` | 354 | Mostly `const` cast away for FOX APIs; check each in the owning stage only if writes follow. |
| `-Wuseless-cast` | 48 | Prune candidates; top: `xfeutils.cpp` (7). |
| `-Wunused-parameter` (C only) | 29 | Vendored `libsn`/`st`; S15. |
| `-Wsign-compare`, `-Wtype-limits` | 17 | Mostly vendored `st`; see leads. |
| `-Wnull-dereference` | 9 | Probably GCC flow-analysis noise; see leads. |
| `-Wimplicit-fallthrough` | 6 | Inspected: intentional FOX-style key and expose handling. |
| `-Wlogical-op` | 5 | Inspected: `EAGAIN`/`EWOULDBLOCK` are equal on Linux. Benign. |
| `-Wdeprecated-copy`, `-Wextra` copy-ctor, enum/int `?:` | 17 | FOX `FXRectangle` copy and `FXDECLARE` copy constructors; low value. |

### Leads by stage

- **S1** `src/xfeutils.cpp:553` and `:1650`: local `execpath` shadows a
  global of the same name. `src/xfeutils.cpp:3948` null-dereference warning
  in `xf_widgetcolors` (check callers can't pass NULL).
- **S2** `src/ArchiveDirectory.cpp:935`: local `start` shadows a parameter.
- **S7** `src/IconList.cpp:593`: local `h` shadows a parameter.
  `src/IconList.cpp:3440` `IconList::selectItem` calls `exit(EXIT_FAILURE)`
  on an out-of-range index (inherited from FOX's `fxerror`): an out-of-range
  call from any caller terminates the app without saving state.
  `src/TabButtons.h:138` `index >= 0` on an unsigned (always true);
  `src/TabButtons.h:130/151/162`, `src/TabButtons.cpp:1519` null-dereference
  warnings.
- **S8** `src/foxhacks.cpp:3619-3620` null-dereference warning on
  `property[0]` after `std::vector` sized from `width*height` (check for
  zero/overflow). `foxhacks.cpp` and `moderncontrols.cpp` are not compiled
  on their own: `main.cpp:31-32` and `XFileWrite.cpp:28-29` `#include` the
  `.cpp` files, so each is compiled twice into two binaries.
- **S9** `src/Preferences.cpp`: 10 locals shadow earlier locals (highest
  count in the tree).
- **S10** `src/ThemeEditor.cpp:1870`: `list->numsortheader < 0` is always
  false because `numsortheader` is `FXuint` (`IconList.h:259`), so this
  "no sort header" skip never happens. `ColorTools.cpp:564/626/781`: local
  `error` shadows the `ColorTools::error` label member.
- **S13** `src/NetworkDiscovery.cpp:1752`: local `source` shadows a
  parameter; 7 locals shadow earlier locals.
- **S14** `automount/xfe-automount.cpp:498`: `ret` shadows an earlier local.
- **S15** `st/` sign-compare and type-limits warnings, `st/config.h:182-185`
  missing initialisers, `libsn` unused parameters.

## Inventory: files nothing builds, installs, packages or documents

Every `.c`/`.cpp` file is compiled (directly or via `#include`) and every
header is included somewhere. Tracked files outside the source tree with no
reference from any build, packaging, script or user-doc file, after removing
standard Autotools/Debian/meta files:

- `sfm_icons_official_3sets.zip` (3.7 MB): old icon sources, **kept at the
  user's request** (PROJECT-HISTORY.md, old-icon-sources note near line
  5428). Info only; the same note covers `icons/desktop_menu_primary` and
  `icons/panel_tray_*`.
- `docs/design/archive-extract-compress-here.patch`: referenced by
  `docs/design/archive-workflow-ideas.md:179-181`, which says it applies with
  `git apply`. At the baseline it **no longer applies** (`src/File.h:3`,
  `src/File.cpp:29`). Stale design doc: S14.
- `RELEASE-NOTES.txt`: referenced only from `PROJECT-HISTORY.md`, not by any
  build, release workflow or package. S14 to decide whether it is needed.
- The tracked generated `configure` has `PACKAGE_VERSION='0.0.4-beta2'`
  while `configure.ac` says `0.0.5-rc1` (S14).
