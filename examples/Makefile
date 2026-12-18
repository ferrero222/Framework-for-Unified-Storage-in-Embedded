# Build the examples with the sample port. Board functions remain external.
CC = gcc
CFLAGS = -std=c99 -Os -Wall -Wextra -Werror -Wno-unused-parameter
CPPFLAGS = -Ifuse_port -I../src/core -I../libs/flashdb/inc -I../libs/fal/inc
STORAGE = $(wildcard ../src/core/*.c ../libs/flashdb/src/*.c ../libs/fal/src/*.c fuse_port/*.c)
MODULES = settings collections sensors journals custom

.PHONY: all signals $(MODULES)
all: signals $(MODULES)

build:
	$(if $(wildcard build),,mkdir build)

signals: | build
	$(CC) $(CFLAGS) $(CPPFLAGS) -I../src/signals ../src/signals/fuse_signals.c fuse_port/fuse_log.c $(wildcard signals/*.c) -o build/signals.exe
	./build/signals.exe

$(MODULES): | build
	$(CC) $(CFLAGS) $(CPPFLAGS) -I../src/$@ -I$@ -r $(STORAGE) $(wildcard ../src/$@/*.c $@/*.c) -o build/$@.o
