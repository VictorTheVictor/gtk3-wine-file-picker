# gtk-wine-file-dialog and the Windows programs that show the dialogs.
#   make; sudo make install   (PREFIX=/usr/local, DESTDIR)
# Either of the two MinGW compilers is enough; the 32-bit program is needed for
# prefixes made with WINEARCH=win32.
CC ?= cc
CFLAGS ?= -O2
MINGW32 ?= i686-w64-mingw32-gcc
MINGW64 ?= x86_64-w64-mingw32-gcc
PKG_CONFIG ?= pkg-config
PREFIX ?= /usr/local
BUILD ?= build/program

warnings = -Wall -Wextra
libraries = -mwindows -lole32 -lshell32 -lcomdlg32 -luser32 -luuid
dialogs = $(if $(shell command -v $(MINGW64)),$(BUILD)/file-dialog.exe) $(if $(shell command -v $(MINGW32)),$(BUILD)/file-dialog32.exe)
$(if $(strip $(dialogs)),,$(error Neither $(MINGW64) nor $(MINGW32) is installed))

all: $(BUILD)/gtk-wine-file-dialog $(dialogs)

$(BUILD)/gtk-wine-file-dialog: helper/program.c
	@mkdir -p $(BUILD)
	$(CC) -std=gnu11 $(warnings) $(CFLAGS) -o $@ $< $$($(PKG_CONFIG) --cflags --libs gio-2.0 x11) $(LDFLAGS)

$(BUILD)/file-dialog.exe: helper/dialog.c
	@mkdir -p $(BUILD)
	$(MINGW64) -std=c11 $(warnings) -O2 -s -municode -o $@ $< $(libraries)

$(BUILD)/file-dialog32.exe: helper/dialog.c
	@mkdir -p $(BUILD)
	$(MINGW32) -std=c11 $(warnings) -O2 -s -municode -o $@ $< $(libraries)

install: all
	install -Dm755 $(BUILD)/gtk-wine-file-dialog $(DESTDIR)$(PREFIX)/bin/gtk-wine-file-dialog
	install -d $(DESTDIR)$(PREFIX)/lib/gtk-wine-file-dialog
	install -m644 $(dialogs) $(DESTDIR)$(PREFIX)/lib/gtk-wine-file-dialog

check: all
	tests/run-program $(BUILD)

clean:
	rm -f $(BUILD)/gtk-wine-file-dialog $(BUILD)/file-dialog.exe $(BUILD)/file-dialog32.exe

.PHONY: all install check clean
