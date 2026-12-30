CC := gcc

# ---- 1. Ultra-low RAM pure-Wayland overlay + tray daemon (NO GTK4 / NO Vulkan / NO GLib!) ----
DAEMON_DEPS := wayland-client wayland-cursor cairo pangocairo libsystemd libpng zlib
DAEMON_CFLAGS := -O2 -Wall -Wextra -std=gnu11 -Isrc/daemon -Ibuild/proto $(shell pkg-config --cflags $(DAEMON_DEPS))
DAEMON_LDFLAGS := $(shell pkg-config --libs $(DAEMON_DEPS)) -lgif -lm

DAEMON_SRC := src/daemon/daemon.c \
              src/daemon/stream_anim.c \
              src/daemon/tray_sdbus.c \
              build/proto/xdg-shell-protocol.c \
              build/proto/wlr-layer-shell-unstable-v1-protocol.c

# ---- 2. On-demand modern GTK4 + libadwaita launcher (exits completely when closed -> 0 MB RAM) ----
HAS_GTK4_LAYER_SHELL := $(shell pkg-config --exists gtk4-layer-shell-0 && echo 1 || echo 0)
LAUNCHER_DEPS := gtk4 libadwaita-1 libsoup-3.0 json-glib-1.0 libpng zlib cairo gdk-pixbuf-2.0 fontconfig
ifeq ($(HAS_GTK4_LAYER_SHELL),1)
LAUNCHER_DEPS += gtk4-layer-shell-0
LAUNCHER_EXTRA_FLAGS := -DHAVE_GTK4_LAYER_SHELL
else
LAUNCHER_EXTRA_FLAGS :=
endif
LAUNCHER_CFLAGS := -O2 -Wall -Wextra -std=gnu11 -Isrc $(LAUNCHER_EXTRA_FLAGS) $(shell pkg-config --cflags $(LAUNCHER_DEPS))
LAUNCHER_LDFLAGS := $(shell pkg-config --libs $(LAUNCHER_DEPS)) -lgif -lm

LAUNCHER_SRC := src/main.c \
                src/config.c \
                src/anim.c \
                src/overlay.c \
                src/tray.c \
                src/online.c \
                src/launcher.c

LAUNCHER_OBJ := $(LAUNCHER_SRC:.c=.o)
DAEMON_OBJ   := $(DAEMON_SRC:.c=.o)

.PHONY: all clean appimage

all: gifanima gifanima-launcher

gifanima: $(DAEMON_OBJ)
	$(CC) -o $@ $(DAEMON_OBJ) $(DAEMON_LDFLAGS)

gifanima-launcher: $(LAUNCHER_OBJ)
	$(CC) -o $@ $(LAUNCHER_OBJ) $(LAUNCHER_LDFLAGS)

src/daemon/%.o: src/daemon/%.c src/daemon/stream_anim.h src/daemon/tray_sdbus.h
	$(CC) $(DAEMON_CFLAGS) -c -o $@ $<

build/proto/%.o: build/proto/%.c
	$(CC) $(DAEMON_CFLAGS) -c -o $@ $<

src/%.o: src/%.c src/app.h
	$(CC) $(LAUNCHER_CFLAGS) -c -o $@ $<

clean:
	rm -f $(DAEMON_OBJ) $(LAUNCHER_OBJ) gifanima gifanima-launcher

appimage: all
	bash packaging/build-appimage.sh
