# StillHere build
#
#   make host        PC build (simulated hardware)      -> build/host/
#   make pi          Raspberry Pi 5 build (cross)        -> build/pi/
#   make mlxdump     camera bring-up tool for the Pi     -> build/pi/mlxdump
#   make test        build + run unit tests (Unity)
#   make check       what the pre-commit hook runs: format-check + host with -Werror + test
#   make asan        unit tests with AddressSanitizer + UBSan
#   make tsan        unit tests (+ the app in sim mode) with ThreadSanitizer
#   make cppcheck    static analysis
#   make format      fix formatting in place (clang-format)
#   make compdb      compile_commands.json for VS Code (needs bear)
#   make deploy      make pi + copy binaries to the Pi
#   make run         deploy + run the app on the Pi in the foreground
#   make clean
#
# Local paths (Buildroot output dir, Pi address) go in config.mk, which is not in git.
# Copy config.mk.example to config.mk and edit it.

-include config.mk

# ---- toolchains -------------------------------------------------------------
BR_OUTPUT     ?= $(HOME)/buildroot/output
CROSS_COMPILE ?= $(BR_OUTPUT)/host/bin/aarch64-buildroot-linux-gnu-
HOST_CC       ?= gcc
PI_CC         ?= $(CROSS_COMPILE)gcc

PI_HOST ?= stillhere-pi

# ---- flags --------------------------------------------------------------------
# _GNU_SOURCE: CLOCK_BOOTTIME and a few Linux-only calls we use.
CFLAGS_COMMON := -std=c11 -D_GNU_SOURCE -O2 -g -pthread \
                 -Wall -Wextra -Wshadow -Wpointer-arith -Wstrict-prototypes \
                 -Wmissing-prototypes -Wformat=2 -Wundef \
                 -Werror -Iinclude -MMD -MP
# -Werror always: a warning is a bug we haven't understood yet. It also keeps "make check" honest
# (objects built earlier can't hide a warning, because they were built with the same flags).
LDLIBS_COMMON := -pthread -lm

# Third-party code is compiled with its own (quieter) flags: we don't fix other people's warnings.
CFLAGS_3RD := -std=c11 -O2 -g -w -Ithird_party/melexis -Ithird_party/unity

# ---- sources ----------------------------------------------------------------
CORE_SRC := $(wildcard src/core/*.c)
GFX_SRC  := $(wildcard src/gfx/*.c)
APP_SRC  := $(wildcard src/app/*.c)
SIM_SRC  := $(wildcard src/hal/sim/*.c)
PI_SRC   := $(wildcard src/hal/pi/*.c)
SUP_SRC  := $(wildcard src/supervisor/*.c)
TEST_SRC := $(wildcard tests/unit/test_*.c)

HOST_APP_SRC := $(CORE_SRC) $(GFX_SRC) $(APP_SRC) $(SIM_SRC)
PI_APP_SRC   := $(CORE_SRC) $(GFX_SRC) $(APP_SRC) $(PI_SRC)

# The app only links once it has a main (src/app/). Until then the targets just say so.
HAVE_APP := $(strip $(APP_SRC))
HAVE_SUP := $(strip $(SUP_SRC))

# obj path: build/<flavor>/obj/<source path>.o
objs = $(patsubst %.c,build/$(1)/obj/%.o,$(2))

# Keep test objects between runs (make deletes "intermediate" files otherwise).
.SECONDARY:

.PHONY: all host pi mlxdump test check asan tsan cppcheck format format-check compdb deploy run clean help
all: host

help:
	@sed -n '3,18p' Makefile

# ---- host (PC, simulated hardware) -----------------------------------------
HOST_BINS := $(strip $(if $(HAVE_APP),build/host/stillhere) $(if $(HAVE_SUP),build/host/stillhere-supervisor))

host: $(HOST_BINS)
	@$(if $(HOST_BINS),,echo "host: nothing to link yet - no main in src/app - compiled objects only")
	@$(if $(HOST_BINS),,$(MAKE) --no-print-directory host-objs)

host-objs: $(call objs,host,$(CORE_SRC) $(GFX_SRC) $(SIM_SRC))

build/host/stillhere: $(call objs,host,$(HOST_APP_SRC))
	$(HOST_CC) -o $@ $^ $(LDLIBS_COMMON)

build/host/stillhere-supervisor: $(call objs,host,$(SUP_SRC))
	$(HOST_CC) -o $@ $^ $(LDLIBS_COMMON)

build/host/obj/%.o: %.c
	@mkdir -p $(dir $@)
	$(HOST_CC) $(CFLAGS_COMMON) $(EXTRA_CFLAGS) -c $< -o $@

# ---- pi (cross-compiled with the Buildroot toolchain) -------------------------
PI_BINS := $(strip $(if $(HAVE_APP),build/pi/stillhere) $(if $(HAVE_SUP),build/pi/stillhere-supervisor))

pi: $(PI_BINS)
	@$(if $(PI_BINS),,echo "pi: nothing to link yet - no main in src/app")
	@$(if $(PI_BINS),file $(PI_BINS),true)

# Melexis is linked in once our I2C glue for it (src/hal/pi/mlx_i2c.c) exists.
MLX_OBJ := $(if $(wildcard src/hal/pi/mlx_i2c.c),build/pi/obj/third_party/melexis/MLX90640_API.o)

build/pi/stillhere: $(call objs,pi,$(PI_APP_SRC)) $(MLX_OBJ)
	$(PI_CC) -o $@ $^ $(LDLIBS_COMMON) -lgpiod $(EXTRA_LDFLAGS)

build/pi/stillhere-supervisor: $(call objs,pi,$(SUP_SRC))
	$(PI_CC) -o $@ $^ $(LDLIBS_COMMON) $(EXTRA_LDFLAGS)

build/pi/obj/third_party/%.o: third_party/%.c
	@mkdir -p $(dir $@)
	$(PI_CC) $(CFLAGS_3RD) -c $< -o $@

build/pi/obj/%.o: %.c
	@mkdir -p $(dir $@)
	$(PI_CC) $(CFLAGS_COMMON) -Ithird_party/melexis $(EXTRA_CFLAGS) -c $< -o $@

# Bring-up tool: text heat map, I2C timing and frame recording, on top of the camera HAL only.
mlxdump: build/pi/mlxdump
	@file build/pi/mlxdump

build/pi/mlxdump: $(call objs,pi,tools/mlxdump.c src/hal/pi/camera.c src/hal/pi/mlx_i2c.c) $(MLX_OBJ)
	$(PI_CC) -o $@ $^ $(LDLIBS_COMMON) $(EXTRA_LDFLAGS)

# ---- unit tests (Unity) -----------------------------------------------------
# Every tests/unit/test_X.c is its own program, linked with the objects of src/core/ and src/gfx/
# (pure logic, no hardware) and Unity. Objects live per flavor (test / asan / tsan) so each gets its own flags, and
# -MMD gives every object its own .d file - so changing a header rebuilds exactly what uses it.
# $(1) = flavor, $(2) = extra flags
define test_rules
build/$(1)/tests/%: build/$(1)/obj/tests/unit/%.o $(call objs,$(1),$(CORE_SRC) $(GFX_SRC)) build/$(1)/unity.o
	@mkdir -p $$(dir $$@)
	$(HOST_CC) $(2) -o $$@ $$^ $(LDLIBS_COMMON)
build/$(1)/obj/%.o: %.c
	@mkdir -p $$(dir $$@)
	$(HOST_CC) $(CFLAGS_COMMON) $(2) -Ithird_party/unity -c $$< -o $$@
build/$(1)/unity.o: third_party/unity/unity.c
	@mkdir -p $$(dir $$@)
	$(HOST_CC) $(CFLAGS_3RD) $(2) -c $$< -o $$@
endef

# -fno-sanitize-recover: UBSan stops the program (non-zero exit) instead of printing and going on.
SAN_ASAN := -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -O1
SAN_TSAN := -fsanitize=thread -O1

$(eval $(call test_rules,test,))
$(eval $(call test_rules,asan,$(SAN_ASAN)))
$(eval $(call test_rules,tsan,$(SAN_TSAN)))

TESTS      = $(patsubst tests/unit/%.c,build/$(1)/tests/%,$(TEST_SRC))
run_tests  = @set -e; n=0; for t in $(1); do echo "== $$t"; $$t; n=$$((n+1)); done; echo "$(2): $$n test program(s) passed"

test: $(call TESTS,test)
	$(call run_tests,$(call TESTS,test),test)

asan: $(call TESTS,asan)
	$(call run_tests,$(call TESTS,asan),asan)

# The app also runs under TSan: 20 s on the PC with KEY1 (a full calibration), KEY2 and the PIR
# typed in, so all four threads talk to each other.
TSAN_KEYS := (sleep 1; echo 1; sleep 15; echo 2; echo p; sleep 1; echo o)
tsan: $(call TESTS,tsan)
	$(call run_tests,$(call TESTS,tsan),tsan)
	@$(if $(HAVE_APP),$(MAKE) --no-print-directory build/tsan-app/stillhere && $(TSAN_KEYS) | build/tsan-app/stillhere --calib build/tsan-app/calib.bin --log build/tsan-app/log.csv --run-for 20,true)

build/tsan-app/stillhere: $(call objs,tsan-app,$(HOST_APP_SRC))
	$(HOST_CC) $(SAN_TSAN) -o $@ $^ $(LDLIBS_COMMON)

build/tsan-app/obj/%.o: %.c
	@mkdir -p $(dir $@)
	$(HOST_CC) $(CFLAGS_COMMON) $(SAN_TSAN) -c $< -o $@

# ---- quality gates ------------------------------------------------------------
OUR_C := $(shell find src include tests/unit tools -name '*.[ch]' 2>/dev/null)

format:
	@$(if $(OUR_C),clang-format -i $(OUR_C),true)

format-check:
	@$(if $(OUR_C),clang-format --dry-run --Werror $(OUR_C),true)
	@echo "format: ok"

cppcheck:
	cppcheck --quiet --error-exitcode=1 --std=c11 --enable=warning,style,performance,portability \
	         --inline-suppr --suppress=missingIncludeSystem --check-level=exhaustive \
	         -D__linux__ -Iinclude \
	         $(if $(OUR_C),src tests/unit,--version)

check:
	@$(MAKE) --no-print-directory format-check
	@$(MAKE) --no-print-directory host
	@$(MAKE) --no-print-directory test

# Records every compiler call into compile_commands.json, so VS Code knows the flags and include paths.
# Uses bear if it's installed, otherwise compiledb (pip).
compdb:
	@if command -v bear >/dev/null 2>&1; then \
	    bear -- $(MAKE) --no-print-directory -B host test; \
	else \
	    compiledb -o compile_commands.json $(MAKE) --no-print-directory -B host test; \
	fi

# ---- Pi -----------------------------------------------------------------------
# Deploy over the installed package (/usr/bin), so a reboot runs the same version we tested.
# The init script stops the supervisor cleanly - it closes the watchdog with the magic 'V' on
# SIGTERM, otherwise the Pi would reboot ~10 s after every deploy.
# Dropbear has no SFTP server, and new scp uses SFTP by default: -O = old scp protocol.
deploy: pi
	ssh root@$(PI_HOST) '/etc/init.d/S99stillhere stop 2>/dev/null || killall stillhere-supervisor stillhere 2>/dev/null; true'
	scp -O $(PI_BINS) root@$(PI_HOST):/usr/bin/

# Runs in the foreground until Ctrl+C. For a timed run: make run ARGS="--run-for 30"
run: deploy
	ssh -t root@$(PI_HOST) '/usr/bin/stillhere $(ARGS)'

clean:
	rm -rf build compile_commands.json

-include $(shell find build -name '*.d' 2>/dev/null)
