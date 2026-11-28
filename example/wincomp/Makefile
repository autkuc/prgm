CC ?= cc
CFLAGS ?= -std=c99 -Wall -Wextra -O2 -fPIC
PRGM_CFLAGS ?= $(shell pkg-config --cflags prgm 2>/dev/null || echo "-I../../include")

PREFIX ?= /usr/local
LIBDIR ?= $(shell pkg-config --variable=libdir prgm 2>/dev/null || echo "$(PREFIX)/lib")
PLUGIN_DIR ?= $(LIBDIR)/prgm/plugins
DESTDIR ?=

PLUGIN = wincomp.so

all: $(PLUGIN)

$(PLUGIN): wincomp.c
	$(CC) $(CFLAGS) -shared $(PRGM_CFLAGS) -o $@ $<

install: $(PLUGIN)
	install -d $(DESTDIR)$(PLUGIN_DIR)
	install -m 755 $(PLUGIN) $(DESTDIR)$(PLUGIN_DIR)/

clean:
	rm -f wincomp.so wincomp.dll

.PHONY: all install clean