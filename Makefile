CFLAGS ?= -O2
VERSION := $(shell sed -n "s/^[[:space:]]*Version[[:space:]]*=[[:space:]]*'\([0-9.]*\)'.*/\1/p" version.psd1)
BUILD_NUMBER ?= $(shell sed -n 's/^[[:space:]]*BuildNumber[[:space:]]*=[[:space:]]*\([0-9][0-9]*\).*/\1/p' version.psd1)

sources := $(filter-out src/memwatch.c,$(wildcard src/*.c src/commands/*.c))
headers := $(filter-out src/version.h,$(wildcard src/*.h src/commands/*.h))
optimization := $(lastword $(filter -O%,$(CFLAGS)))

.PHONY: all clean FORCE
all: build/isotool

build/isotool: $(sources) $(headers) build/version.h
	$(CC) -Ibuild -Isrc -D_POSIX_C_SOURCE=200809L -D_FILE_OFFSET_BITS=64 $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $(sources) $(LDLIBS) -o $@

build/version.h: src/version.h.in version.psd1 Makefile FORCE | build
	sed -e 's/@ISO_TOOL_VERSION@/$(VERSION)/g' \
	    -e 's/@ISO_TOOL_BUILD_NUMBER@/$(BUILD_NUMBER)/g' \
	    -e 's/"@ISO_TOOL_BUILD_DATE@"/__DATE__/g' \
	    -e 's/@ISO_TOOL_BUILD_FLAVOR@/Linux/g' \
	    -e 's/"@ISO_TOOL_COMPILER@"/"$(notdir $(lastword $(CC))) " __VERSION__/g' \
	    -e "s/@ISO_TOOL_ARCHITECTURE@/$$($(CC) -dumpmachine)/g" \
	    -e 's/@ISO_TOOL_OPTIMIZATION@/$(or $(optimization),default)/g' $< > $@.tmp
	@cmp -s $@.tmp $@ && rm -f $@.tmp || mv -f $@.tmp $@

build:
	mkdir -p $@

clean:
	$(RM) build/isotool build/version.h build/version.h.tmp
