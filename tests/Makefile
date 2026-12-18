# FUSE host tests. Run make -C tests from the library directory.
CC = gcc
CFLAGS = -std=c99 -Os -Wall -Wextra -Werror -Wno-unused-parameter
CPPFLAGS = -DFDB_USING_NATIVE_ASSERT -I../src/core -I../src/settings -I../src/signals -I../src/collections -I../src/sensors -I../src/journals \
           -I../libs/flashdb/inc -I../libs/fal/inc

SOURCES = $(wildcard ../src/core/*.c ../src/settings/*.c ../src/signals/*.c ../libs/flashdb/src/*.c ../libs/fal/src/*.c)
HEADERS = $(wildcard ../src/core/*.h ../src/settings/*.h ../src/signals/*.h ../libs/flashdb/inc/*.h ../libs/fal/inc/*.h)

RECORDS = build/test_COLLECTIONS_ONLY.exe build/test_SENSORS_ONLY.exe build/test_RECORDS.exe
STORAGE = $(filter-out ../src/settings/%.c ../src/signals/%.c,$(SOURCES))
build/test_COLLECTIONS_ONLY.exe: MODULES = ../src/collections/fuse_collections.c
build/test_SENSORS_ONLY.exe: MODULES = ../src/sensors/fuse_sensors.c
build/test_RECORDS.exe: MODULES = ../src/collections/fuse_collections.c ../src/sensors/fuse_sensors.c

JOURNALS = build/test_JOURNALS_ONLY.exe build/test_JOURNALS_KV.exe
MULTI = build/test_MULTI.exe build/test_KV_ONLY.exe build/test_OVERLAP.exe

.PHONY: test
test: examples build/test_RAW_ONLY.exe build/test_CUSTOM.exe $(JOURNALS) $(RECORDS) build/test_SIGNALS.exe $(MULTI) build/test_BADGE.exe build/test_TOKEN.exe build/test_LOGGER.exe
	./build/test_RAW_ONLY.exe
	./build/test_CUSTOM.exe
	./build/test_JOURNALS_ONLY.exe build/ts.bin
	./build/test_JOURNALS_ONLY.exe build/ts.bin restart
	./build/test_JOURNALS_KV.exe build/ts_kv.bin
	./build/test_JOURNALS_KV.exe build/ts_kv.bin restart
	./build/test_COLLECTIONS_ONLY.exe
	./build/test_SENSORS_ONLY.exe
	./build/test_RECORDS.exe build/records.bin
	./build/test_RECORDS.exe build/records.bin restart
	./build/test_SIGNALS.exe
	./build/test_MULTI.exe
	./build/test_KV_ONLY.exe
	./build/test_OVERLAP.exe
	./build/test_BADGE.exe
	./build/test_TOKEN.exe
	./build/test_LOGGER.exe

.PHONY: examples settings signals collections sensors journals custom
examples:
	$(MAKE) -C ../examples all

settings signals collections sensors journals custom:
	$(MAKE) -C ../examples $@

build:
	$(if $(wildcard build),,mkdir build)

build/test_SIGNALS.exe: $(SOURCES) $(HEADERS) fuse_cfg.h signals.c flash.c flash.h Makefile | build
	$(CC) $(CFLAGS) $(CPPFLAGS) -I. $(filter %.c,$^) -o $@

build/test_BADGE.exe: $(SOURCES) $(HEADERS) fuse_cfg.h badge.c flash.c flash.h Makefile | build
	$(CC) $(CFLAGS) $(CPPFLAGS) -DBADGE -I. $(filter %.c,$^) -o $@

build/test_KV_ONLY.exe: EXCLUDE = ../src/settings/%.c
$(MULTI): build/test_%.exe: $(SOURCES) $(HEADERS) multi/main.c multi/fuse_cfg.h Makefile | build
	$(CC) $(CFLAGS) $(CPPFLAGS) -D$* -Imulti $(filter-out $(EXCLUDE),$(filter %.c,$^)) -o $@

build/test_%.exe: $(SOURCES) $(HEADERS) settings.c flash.c flash.h fuse_cfg.h Makefile | build
	$(CC) $(CFLAGS) $(CPPFLAGS) -D$* -I. $(filter %.c,$^) -o $@

$(JOURNALS): build/test_%.exe: $(STORAGE) $(HEADERS) $(wildcard ../src/journals/*.[ch]) journals/main.c journals/fuse_cfg.h Makefile | build
	$(CC) $(CFLAGS) $(CPPFLAGS) -D$* -Ijournals $(filter %.c,$^) -o $@

$(RECORDS): build/test_%.exe: $(STORAGE) $(HEADERS) $(wildcard ../src/collections/*.[ch] ../src/sensors/*.[ch]) records/main.c records/fuse_cfg.h Makefile | build
	$(CC) $(CFLAGS) $(CPPFLAGS) -D$* -Irecords $(STORAGE) $(MODULES) records/main.c -o $@

build/test_RAW_ONLY.exe: $(wildcard ../src/core/*.c ../libs/fal/src/*.c) $(HEADERS) custom/main.c custom/fuse_cfg.h Makefile | build
	$(CC) $(CFLAGS) $(CPPFLAGS) -DRAW_ONLY -Icustom $(filter %.c,$^) -o $@

build/test_CUSTOM.exe: $(STORAGE) $(HEADERS) $(wildcard ../src/journals/*.[ch] ../examples/custom/custom.[ch]) custom/main.c custom/fuse_cfg.h Makefile | build
	$(CC) $(CFLAGS) $(CPPFLAGS) -Icustom -I../examples/custom $(filter %.c,$^) -o $@

POWER = build/test_POWER_1.exe build/test_POWER_32.exe
.PHONY: power
power: $(POWER)
	python power/run.py $(POWER)

$(POWER): build/test_POWER_%.exe: $(STORAGE) $(HEADERS) $(wildcard ../src/settings/*.c ../src/collections/*.[ch] ../src/sensors/*.[ch] ../src/journals/*.[ch]) power/main.c power/fuse_cfg.h Makefile | build
	$(CC) $(CFLAGS) $(CPPFLAGS) -DFUSE_WRITE_GRAN=$* -Ipower $(filter %.c,$^) -o $@
