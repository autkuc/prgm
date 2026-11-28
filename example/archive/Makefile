# Simple standalone Makefile to build the archive plugin outside the core prgm build
CC ?= cc
CFLAGS ?= -std=c99 -Wall -Wextra -O2 -fPIC
PRGM_CFLAGS ?= $(shell pkg-config --cflags prgm 2>/dev/null || echo "-I../../include")
ARCHIVE_CFLAGS ?= $(shell pkg-config --cflags libarchive 2>/dev/null)
ARCHIVE_LIBS ?= $(shell pkg-config --libs libarchive 2>/dev/null || echo "-larchive")

PREFIX ?= /usr/local
LIBDIR ?= $(shell pkg-config --variable=libdir prgm 2>/dev/null || echo "$(PREFIX)/lib")
PLUGIN_DIR ?= $(LIBDIR)/prgm/plugins
DESTDIR ?=

ifeq ($(shell uname -s),Darwin)
  PLUGIN = archive.dylib
else
  PLUGIN = archive.so
endif

all: $(PLUGIN)

$(PLUGIN): archive.c
	$(CC) $(CFLAGS) -shared $(PRGM_CFLAGS) $(ARCHIVE_CFLAGS) -o $@ $< $(ARCHIVE_LIBS)

install: $(PLUGIN)
	install -d $(DESTDIR)$(PLUGIN_DIR)
	install -m 755 $(PLUGIN) $(DESTDIR)$(PLUGIN_DIR)/

clean:
	rm -f archive.so archive.dylib

.PHONY: all install clean