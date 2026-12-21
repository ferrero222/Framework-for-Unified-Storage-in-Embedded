# FUSE — Framework for Unified Storage in Embedded

## 1. Overview

Firmware often needs to save device settings, log errors, or record sensor readings in a black box. Each task has different storage requirements. Settings must survive a restart, while a black box needs to keep recording new readings even when the storage is full.

**FUSE** is a C framework for microcontrollers. You choose the modules you need and describe your data. FUSE manages storage, validates records, recovers data after a failure when possible, and reports errors to your application.

FUSE uses **FlashDB** to store data and **FAL** to access different memory devices. You can use the modules individually or together, with or without an operating system.

## 2. Project structure

- [src/core](src/core) — shared code for accessing memory devices and managing partitions.
- [src](src) — source files and headers for each module, grouped by module.
- [libs](libs) — FlashDB and FAL with modifications for FUSE.
- [examples](examples) — module examples and the [board port](examples/fuse_port) they share.
- [tests](tests) — tests that run on a PC and simulate memory devices, failures, and restarts.

## 3. Modules and examples

Start with `main.c` in each example to see how to initialize the module and work with its data. The same folder contains the application's tables and configuration.

The examples also show how to port FUSE to your board. Define your devices and partitions in the [memory map](examples/fuse_port/fuse_fal_cfg.h). The [SPI NOR](examples/fuse_port/fuse_fal_nor.c) and [I²C EEPROM](examples/fuse_port/fuse_fal_eeprom.c) ports show where to call your board driver's read, write, and erase functions.

### [Settings](examples/settings/main.c) — device settings

Define all settings in one table. For each setting, specify its type, factory default, and valid range. Then register its consumers — the parts of your firmware that use that setting.

For example, when a user changes the screen brightness, FUSE checks the new value, saves it, and updates the display driver's local copy. The driver can subscribe to changes and apply the new brightness immediately.

### [Collections](examples/collections/main.c) — fixed-size records

Choose the size of each record and the number of slots. For example, a collection might hold up to 32 access cards. You can add, read, update, or delete individual cards. Deleting a card frees its slot without changing the slot numbers of the other cards.

### [Sensors](examples/sensors/main.c) — sensor configuration and readings

Reserve a set of sensor slots in advance. At runtime, your application can add a sensor to a free slot, replace it, or remove it. The sensor's configuration, including its type and address, survives a restart. The current reading lives in RAM, and your application updates it each time it polls the sensor.

### [Signals](examples/signals/main.c) — live values

Use a table to specify which variables the application can read or write. For example, the power module updates the battery voltage, and the display and communications modules read it through FUSE. All signal operations take place in RAM.

### [Journals](examples/journals/main.c) — event logs and black box recording

Create separate journals for errors, events, or measurements and append records as they arrive. When a journal fills up, it can stop accepting records or overwrite the oldest data. You can read the history in either direction, one record at a time or in batches.

### [Custom](examples/custom/main.c) — custom storage logic

This example shows how to use the FUSE core for your own storage needs. The application saves a boot counter under a key and accesses a separate region of memory directly.

**Check the address of the `scratch` partition before running Custom on your board. The example erases this partition every time it runs.**

## 4. Practical considerations

**Memory usage.** In a Cortex-M4 build with all modules and nine partitions, FUSE, FlashDB, and FAL together used about **2 KiB of static RAM** and **26 KiB for code and constants**. We measured a build optimized for size with logging disabled, before the linker removed unused functions. Budget separately for the stack, board drivers, application tables, and data. For example, the Sensors example reserves an additional 768 bytes of RAM for 32 sensor configurations and readings, even when every slot is empty.

**Storage capacity.** Metadata takes up some of the available space. In the black box example, a 512 KiB partition holds 10,624 readings of 8 bytes each. At 10 readings per second, that gives you about 18 minutes of history. Once the journal fills up, it frees space one sector at a time, erasing 83 old readings at once.

**Performance.** Reading a signal only requires RAM access. Writing to flash can take considerably longer, especially when a sector needs to be erased. On your board, measure how long it takes to write a typical record, switch to a new sector, and start up with a full database.

**Locks and critical sections.** If multiple tasks use FUSE, use a separate lock for each module and a shared lock for storage access. A short critical section can protect a signal while you copy it. Keep interrupts enabled during flash writes and erases. If an interrupt handler produces data that needs to be saved, queue it for a task to write later.
