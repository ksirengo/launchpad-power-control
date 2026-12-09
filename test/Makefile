# Host-side tests: build and run with a native C compiler (gcc or clang).
#   make -C test          build and run all tests
#   make -C test csv      also write waveforms to test/out/*.csv

CC      ?= cc
CFLAGS  ?= -std=c99 -O2 -Wall -Wextra -Wno-unknown-pragmas -D_DEFAULT_SOURCE
LDLIBS  = -lm

SRC_CTRL = ../src/control/ctrl.c
SRC_APP  = ../src/app/app_buck.c ../src/app/app_inverter.c
OUT      = build

.PHONY: all run csv clean

all: run

$(OUT):
	mkdir -p $(OUT)

HDRS     = ../src/config.h ../src/app/app.h ../src/control/ctrl.h test_util.h

$(OUT)/test_ctrl: test_ctrl.c $(SRC_CTRL) $(HDRS) | $(OUT)
	$(CC) $(CFLAGS) -o $@ $(filter %.c,$^) $(LDLIBS)

$(OUT)/sim_ol: sim.c $(SRC_APP) $(SRC_CTRL) $(HDRS) | $(OUT)
	$(CC) $(CFLAGS) -DINV_CONTROL_MODE=0 -o $@ $(filter %.c,$^) $(LDLIBS)

$(OUT)/sim_cl: sim.c $(SRC_APP) $(SRC_CTRL) $(HDRS) | $(OUT)
	$(CC) $(CFLAGS) -DINV_CONTROL_MODE=1 -o $@ $(filter %.c,$^) $(LDLIBS)

# Run every binary even if an earlier one fails, then fail if any did.
run: $(OUT)/test_ctrl $(OUT)/sim_ol $(OUT)/sim_cl
	@rc=0; \
	echo "=== control blocks ===";                  ./$(OUT)/test_ctrl || rc=1; \
	echo "=== simulation, inverter open loop ===";   ./$(OUT)/sim_ol    || rc=1; \
	echo "=== simulation, inverter closed loop ==="; ./$(OUT)/sim_cl    || rc=1; \
	if [ $$rc -ne 0 ]; then echo "SOME TESTS FAILED"; else echo "ALL TESTS PASSED"; fi; \
	exit $$rc

csv: $(OUT)/sim_ol $(OUT)/sim_cl
	mkdir -p out
	./$(OUT)/sim_ol out
	./$(OUT)/sim_cl out

clean:
	rm -rf $(OUT) out
