# gtk3-wine-file-picker

GTK 3.24.52 with Windows' file dialogs, as [Wine](https://www.winehq.org) shows them.

This is a fork of [GTK](https://gitlab.gnome.org/GNOME/gtk), from its release 3.24.52. GTK's own README
is [here](../README.md). Where GTK would show its file dialog, this one starts a small program,
`gtk-wine-file-dialog`, which shows Wine's and hands the result to the application. The applications need no
change and notice nothing.

| Branch | |
| --- | --- |
| `theme-engine` (default) | the file dialogs, and theme engines for GTK 3 |
| `file-dialogs` | the file dialogs only |
| `gtk-3-24` | GTK's own branch, unchanged |

The changes to GTK are in [gtk/gtkqtfiledialog.c](../gtk/gtkqtfiledialog.c); the rest is in
[file-picker](../file-picker). The same for GTK 2 is in gtk2-wine-file-picker.

## Try it

```
file-picker/try PROGRAM
```

Close the program first if it is running. The first time, this builds GTK and `gtk-wine-file-dialog` in
`file-picker/build`. It installs nothing. It needs a C compiler, MinGW (`x86_64-w64-mingw32-gcc`,
`i686-w64-mingw32-gcc` or both), and the headers of GTK, meson and ninja.

It uses the Wine prefix in `WINEPREFIX`, or `~/.wine`. There must be one already (`wineboot` makes it);
without it, GTK's dialog appears.

## Install

Build GTK as your distribution does, from this source instead of the release:

```
meson setup build --prefix=/usr --buildtype=release
meson compile -C build
sudo meson install -C build
```

This replaces the system's GTK 3. It is safer to build it as a package of your distribution, which can be
removed again. To use it for some programs only, install it elsewhere and set `LD_LIBRARY_PATH` for them.

Then the program:

```
make -C file-picker
sudo make -C file-picker install PREFIX=/usr
```

## When it is used

Always, unless `GTK_QT_FILE_DIALOG=0` is set. (The variables are named as in gtk3-qt-file-picker, whose
change to GTK this is.) GTK's own dialog still appears if the program is missing or fails, if there is no Wine
prefix, and when an application has put its own buttons or widgets into the dialog.

Which of Windows' dialogs appears depends on the Windows version that the prefix is set to (`winecfg`):

| Windows version | Dialog | `GTK_WINE_FILE_DIALOG_STYLE` |
| --- | --- | --- |
| Vista and later | the item dialog (`IFileDialog`) | `vista` |
| 2000, Me, XP | `GetOpenFileName`, with the places bar | `2000` |
| 95, 98, NT 4.0 | `GetOpenFileName` | `95` |
| 3.x | that of Windows 3.x | `3.x` |

The variable chooses another one. `GTK_WINE_FILE_DIALOG_BITS=32` uses the 32-bit program in a 64-bit prefix;
`WINE` is the Wine to start. The look is the prefix's: its theme, colors and fonts.

The first dialog takes some seconds if Wine is not running yet.

## What it covers

`GtkFileChooserDialog`, `GtkFileChooserNative` and `GtkFileChooserButton`: opening
and saving, one or several files, folders, filters (patterns and file types),
suggested names, the question before a file is overwritten, places added by the
application.

An application's own options below the file list (`extra_widget`, or the choices
of `GtkFileChooserNative`) cannot be part of Wine's dialog. They appear in a small
window after it. `GTK_QT_FILE_DIALOG_EXTRAS` changes that: `skip` leaves them as
they are, `gtk` shows GTK's dialog for such applications.

Not covered:

- GTK 4. It asks xdg-desktop-portal.
- The application's window on Wayland: the dialog is not tied to it.
- Applications with a file chooser built into a window of their own
  (`GtkFileChooserWidget`), such as GIMP.
- Previews that an application draws in the dialog.
- Applications that bring their own GTK (Flatpak, Snap, AppImage).

## Theme engines

GTK 3 has only CSS themes since 3.14. The branch `theme-engine` lets a module draw instead: with
`GTK3_THEME_ENGINE=FILE.so`, that module supplies the theme's CSS (sizes, colors, fonts) and is offered each
box before GTK draws it. The interface is described in [gtk/gtkthemeengine.h](../gtk/gtkthemeengine.h). Without
that variable, GTK draws as ever. No module is included here.

## Tests

```
file-picker/tests/run 3 file-picker/build/lib
file-picker/tests/run-program
```

The first puts a script in place of the program, and checks what it is asked and what the application gets, for
each way of showing a file dialog. It needs Xvfb. The second puts a script in place of Wine. Neither touches the
desktop.

## How the two talk

GTK starts `gtk-wine-file-dialog` (or `GTK_QT_FILE_DIALOG_PROGRAM`) with a socket
as its standard input. Each line is a key, or a key and a value with URI escapes.

| From GTK | |
| --- | --- |
| `mode=` | `open`, `save`, `folder` or `create-folder` |
| `title=`, `accept=` | of the window and its button |
| `name=`, `class=` | of the application |
| `parent=` | `x11:` and the window in hexadecimal, or `wayland:` and an xdg-foreign handle |
| `folder=`, `file-name=`, `select=` | where to start |
| `filter=`, then `glob=` and `mime=` | one for each filter; `selected-filter=` by number |
| `shortcut=`, `scheme=` | places; URI schemes the application can open |
| `modal`, `multiple`, `hidden`, `confirm`, `no-new-folders` | `=1` if so |
| `show` | the end of the request |
| `raise` | later: bring the dialog to the front |

The answer is `file=` for each file, `folder=` and `filter=`, then `accept`; or
`cancel`. If the socket closes, the program ends.

## License

LGPL-2.1-or-later, as GTK ([COPYING](../COPYING)).

Nothing of Microsoft's is in this repository, and nothing of it was disassembled for it: the dialogs are asked
for through Windows' documented functions, and Wine shows them.
