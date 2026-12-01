# Snob 1.2 - native Linux build (all platform translation units are guarded).
# Requires only a C99 compiler, GNU Make, Python 3 for 'make test'.
CC = cc
CFLAGS ?= -O2 -g -std=c99 -Wall -Wextra
CPPFLAGS ?=
CPPFLAGS += -I. -I../pcre -I../pcre/pcre-4.5
LDFLAGS ?=
LDLIBS ?=

SNOB_SOURCES = extconf.c loadconf.c parseconf.c filespec.c \
 platform_linux.c platform_win.c windings.c \
 snobapif.c snoberr.c snobiter.c snoblog.c snobmain.c snobnames.c \
 snobobf.c snobproc.c snobrsrv.c
PCRE_SOURCES = ../pcre/chartables.c ../pcre/pcre-4.5/get.c \
 ../pcre/pcre-4.5/maketables.c ../pcre/pcre-4.5/pcre.c ../pcre/pcre-4.5/study.c
OBJECTS = $(SNOB_SOURCES:.c=.o) $(PCRE_SOURCES:.c=.o)

.PHONY: all clean test
all: snob

snob: $(OBJECTS)
	$(CC) $(LDFLAGS) -o $@ $(OBJECTS) $(LDLIBS)

%.o: %.c
	$(CC) $(CPPFLAGS) $(CFLAGS) -c -o $@ $<

test: snob
	python3 tests/linux_smoke.py

clean:
	rm -f $(OBJECTS) snob
