################################################################################
#
# Targets:
#   test           Build and run tests, then compile-fail tests.
#   test-fail      Compile-fail tests only.
#   test-replay    Failing properties report a seed that --seed reproduces.
#   test-san       Tests with AddressSanitizer and UndefinedBehaviorSanitizer.
#   test-valgrind  Tests under valgrind, with annotations (KC_VALGRIND).
#   test-ndebug    Tests with NDEBUG.
#   test-fortify   Tests optimized, with _FORTIFY_SOURCE=3.
#   test-nofork    Tests without fork (the non-POSIX fallback).
#   verify         Model check test/verify with ESBMC (KC_ESBMC).
#   bench          Build optimized and run benchmarks (bench.h), on one CPU.
#   format         Format sources: clang-format, then blank lines around
#                  contract checks (tools/contracts.awk) and blocks
#                  (tools/blocks.awk), then macro backslashes aligned
#                  (tools/backslash.awk).
#   format-check   Fail if any source is not formatted.
#
# Variables:
#   CC=clang   Use another compiler.
#   ARGS=...   Arguments for the runner, e.g. ARGS='-v vec'.
#   BENCH_FLAGS=...  Flags for benchmarks (default: -O2 -DNDEBUG).
#   BENCH_CPU=...    CPU benchmarks are pinned to, if allowed (default: 2).
#   BENCH_REFS=...   Include directories of tables compared with in bench/,
#                    used if present (default: ~/src/Verstable).
#   BUILD=...  Build directory (default: build).
#   CLANG_FORMAT=...  clang-format 21 or later.
#
################################################################################

BUILD ?= build

CFLAGS = -std=gnu23 -g -Wall -Wextra -Wswitch-enum -Wcast-align		\
	 -Wpointer-arith -Wredundant-decls -Wconversion		\
	 -Werror $(XCFLAGS)
CPPFLAGS = -Iinclude -DKC_TESTING
LDLIBS = -lm

# GCC-only warnings.
ifeq ($(findstring clang,$(shell $(CC) --version)),)
CFLAGS += -Wlogical-op
endif

TEST_SRCS = $(wildcard test/*.c)
TEST_OBJS = $(TEST_SRCS:%.c=$(BUILD)/%.o)
FAIL_SRCS = $(wildcard test/fail/*.c)
REPLAY_SRCS = $(wildcard test/replay/*.c)
REPLAY_OBJS = $(BUILD)/test/main.o $(REPLAY_SRCS:%.c=$(BUILD)/%.o)
BENCH_SRCS = $(wildcard bench/*.c)
BENCH_OBJS = $(BENCH_SRCS:%.c=$(BUILD)/%.o)

BENCH_FLAGS ?= -O2 -DNDEBUG
BENCH_REFS ?= $(HOME)/src/Verstable
BENCH_WRAP = -Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc
# Pin to one CPU where taskset can (CPU 2 may not exist or be allowed).
BENCH_CPU ?= 2
BENCH_RUN = $(if $(shell taskset -c $(BENCH_CPU) true 2>/dev/null && echo y),\
		 taskset -c $(BENCH_CPU))
VERIFY_SRCS = $(wildcard test/verify/*.c)

SAN = -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer

FMT_SRCS = $(wildcard include/kc/*.h) $(TEST_SRCS) $(FAIL_SRCS) $(REPLAY_SRCS) \
	   $(VERIFY_SRCS) $(BENCH_SRCS)
CLANG_FORMAT ?= $(or $(shell command -v clang-format 2>/dev/null),	\
		     $(lastword $(sort $(wildcard /usr/lib/llvm/*/bin/clang-format))), \
		     clang-format)

ESBMC ?= esbmc
ESBMC_FLAGS = --std gnu23 -Iinclude -DKC_ESBMC --unwind 8 --memory-leak-check

# Format $$f into $$f.fmt, without a pipe so clang-format's failure is seen.
FMT = { $(CLANG_FORMAT) $$f > $$f.cf						\
	&& awk -f tools/contracts.awk $$f.cf > $$f.ct				\
	&& awk -f tools/blocks.awk $$f.ct > $$f.bl				\
	&& awk -f tools/backslash.awk $$f.bl > $$f.fmt; s=$$?;		\
	rm -f $$f.cf $$f.ct $$f.bl; [ $$s = 0 ]; }

################################################################################

$(BUILD)/run_test: $(TEST_OBJS)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $^ $(LDLIBS)

$(BUILD)/run_replay: $(REPLAY_OBJS)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $^ $(LDLIBS)

$(BUILD)/run_bench: $(BENCH_OBJS)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $^ $(LDLIBS)

$(BUILD)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -c $< -o $@

-include $(TEST_OBJS:.o=.d) $(REPLAY_OBJS:.o=.d) $(BENCH_OBJS:.o=.d)

################################################################################

test: $(BUILD)/run_test test-fail test-replay
	$(BUILD)/run_test $(ARGS)

# Each file must compile cleanly, and must not compile with KC_FAIL.
test-fail:
	@for f in $(FAIL_SRCS); do						\
	  $(CC) $(CPPFLAGS) $(CFLAGS) -Werror -fsyntax-only $$f		\
	    || { echo "FAIL $$f: does not compile without KC_FAIL"; exit 1; };	\
	  if $(CC) $(CPPFLAGS) $(CFLAGS) -Werror -fsyntax-only -DKC_FAIL $$f	\
	       2>/dev/null; then						\
	    echo "FAIL $$f: compiles with KC_FAIL"; exit 1;			\
	  fi;									\
	done
	@echo "$(words $(FAIL_SRCS)) compile-fail tests passed"

# Each property must fail with a reported seed and shrunk stream, fail again
# when replayed with either, and pass on the zero stream.
test-replay: $(BUILD)/run_replay
	@for t in $$($(BUILD)/run_replay --list); do				\
	  out=$$($(BUILD)/run_replay $$t) && { echo "FAIL $$t: passed"; exit 1; }; \
	  s=$$(echo "$$out" | sed -n 's/.*\(--seed 0x[0-9a-f]* --size [0-9]*\).*/\1/p'); \
	  h=$$(echo "$$out" | sed -n 's/.*--stream \([0-9a-f]*\).*/\1/p');	\
	  [ -n "$$s" ] && [ -n "$$h" ]						\
	    || { echo "$$out"; echo "FAIL $$t: no seed or stream"; exit 1; };	\
	  $(BUILD)/run_replay $$s $$t | grep -q -- "$$s"			\
	    || { echo "FAIL $$t: $$s does not reproduce"; exit 1; };		\
	  $(BUILD)/run_replay --stream $$h $$t | grep -q -- "--stream $$h"	\
	    || { echo "FAIL $$t: --stream $$h does not reproduce"; exit 1; };	\
	  $(BUILD)/run_replay --seed 0 --size 0 $$t > /dev/null		\
	    || { echo "FAIL $$t: fails on the zero stream"; exit 1; };	\
	done
	@$(BUILD)/run_replay --cases 1 --seed 0 --list > /dev/null		\
	  || { echo "FAIL: an option's value was read as a pattern"; exit 1; }
	@echo "$$($(BUILD)/run_replay --list | wc -l) replay tests passed"

test-san:
	$(MAKE) BUILD=build/san XCFLAGS="$(SAN)" LDFLAGS="$(SAN)" test

# Exiting on the first error lets death tests detect annotated accesses; their
# expected reports are printed too. Valgrind is slow, so properties run fewer
# cases.
test-valgrind:
	$(MAKE) BUILD=build/valgrind XCFLAGS=-DKC_VALGRIND build/valgrind/run_test
	valgrind -q --error-exitcode=1 --exit-on-first-error=yes		\
	  --leak-check=full build/valgrind/run_test --cases 25 $(ARGS)

test-ndebug:
	$(MAKE) BUILD=build/ndebug XCFLAGS=-DNDEBUG test

test-fortify:
	$(MAKE) BUILD=build/fortify XCFLAGS="-O2 -D_FORTIFY_SOURCE=3" test

test-nofork:
	$(MAKE) BUILD=build/nofork XCFLAGS=-DKC_TEST_NO_FORK test

# Each harness must verify, and must find a violation with KC_FAIL.
verify:
	@mkdir -p $(BUILD)
	@for f in $(VERIFY_SRCS); do					\
	  $(ESBMC) $(ESBMC_FLAGS) $$f > $(BUILD)/verify.log 2>&1	\
	    || { cat $(BUILD)/verify.log; echo "FAIL $$f: does not verify"; exit 1; }; \
	  $(ESBMC) $(ESBMC_FLAGS) -DKC_FAIL $$f 2>&1				\
	    | grep -q "VERIFICATION FAILED"				\
	    || { echo "FAIL $$f: verifies (or errors) with KC_FAIL"; exit 1; }; \
	done
	@echo "$(words $(VERIFY_SRCS)) harnesses verified"

bench:
	$(MAKE) BUILD=build/bench						\
	  XCFLAGS="$(BENCH_FLAGS) -DKC_BENCH_WRAP $(addprefix -I,$(wildcard $(BENCH_REFS)))" \
	  LDFLAGS="$(BENCH_WRAP)" build/bench/run_bench
	$(BENCH_RUN) build/bench/run_bench $(ARGS)

format:
	@for f in $(FMT_SRCS); do					\
	  $(FMT) && mv $$f.fmt $$f || { rm -f $$f.fmt; exit 1; };	\
	done

format-check:
	@for f in $(FMT_SRCS); do					\
	  $(FMT) && diff -u $$f $$f.fmt; s=$$?; rm -f $$f.fmt;		\
	  [ $$s = 0 ] || exit 1;					\
	done

clean:
	-rm -rf build

.PHONY: bench test test-fail test-replay test-san test-valgrind test-ndebug test-fortify test-nofork verify format \
	format-check clean
