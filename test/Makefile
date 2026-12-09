# Host-side tests: build and run with a native C compiler (gcc or clang).
#   make -C test          build and run all tests
#   make -C test csv      also write waveforms to test/out/*.csv
#
# The simulations are built for each control mode and for each board's
# configuration (the boards differ in voltage limits and DC-link voltage).

CC      ?= cc
CFLAGS  ?= -std=c99 -O2 -Wall -Wextra -Wno-unknown-pragmas -D_DEFAULT_SOURCE
LDLIBS  = -lm

SRC_CTRL = ../src/control/ctrl.c
SRC_APP  = ../src/app/app_buck.c ../src/app/app_inverter.c
HDRS     = ../src/config.h ../src/app/app.h ../src/control/ctrl.h test_util.h
OUT      = build

# name : -D flags
SIMS = ol_f28379d cl_f28379d ol_drv8323rs cl_drv8323rs
DEFS_ol_f28379d    = -DCONTROL_MODE=0 -DBOARD_SELECT=1
DEFS_cl_f28379d    = -DCONTROL_MODE=1 -DBOARD_SELECT=1
DEFS_ol_drv8323rs  = -DCONTROL_MODE=0 -DBOARD_SELECT=2
DEFS_cl_drv8323rs  = -DCONTROL_MODE=1 -DBOARD_SELECT=2

.PHONY: all run csv clean

all: run

$(OUT):
	mkdir -p $(OUT)

$(OUT)/test_ctrl: test_ctrl.c $(SRC_CTRL) $(HDRS) | $(OUT)
	$(CC) $(CFLAGS) -o $@ $(filter %.c,$^) $(LDLIBS)

$(OUT)/sim_%: sim.c $(SRC_APP) $(SRC_CTRL) $(HDRS) | $(OUT)
	$(CC) $(CFLAGS) $(DEFS_$*) -o $@ $(filter %.c,$^) $(LDLIBS)

# Run every binary even if an earlier one fails, then fail if any did.
run: $(OUT)/test_ctrl $(addprefix $(OUT)/sim_,$(SIMS))
	@rc=0; \
	echo "=== control blocks ==="; ./$(OUT)/test_ctrl || rc=1; \
	for s in $(SIMS); do \
	  echo "=== simulation: $$s ==="; ./$(OUT)/sim_$$s || rc=1; \
	done; \
	if [ $$rc -ne 0 ]; then echo "SOME TESTS FAILED"; else echo "ALL TESTS PASSED"; fi; \
	exit $$rc

csv: $(addprefix $(OUT)/sim_,$(SIMS))
	@for s in $(SIMS); do mkdir -p out/$$s; ./$(OUT)/sim_$$s out/$$s > /dev/null; done
	@echo "waveforms written to test/out/<build>/*.csv"

clean:
	rm -rf $(OUT) out
