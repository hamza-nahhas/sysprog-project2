# Makefile for minishell (System Programming Term Project 2)

CC      = gcc
CFLAGS  = -std=c11 -Wall -Wextra -Wpedantic -D_XOPEN_SOURCE=700 -Iinclude
TARGET  = minishell

SRC     = $(wildcard src/*.c)
OBJ     = $(patsubst src/%.c,build/%.o,$(SRC))
DEP     = $(OBJ:.o=.d)

# Built-ins run in forked children, so valgrind follows them (--trace-children).
# Only definite/indirect/possible leaks count; "still reachable" blocks a child
# inherits from the shell at _exit() are expected (CONTRACT section 3).
VALGRIND = valgrind
VG_FLAGS = --leak-check=full --show-leak-kinds=definite,indirect,possible \
           --errors-for-leak-kinds=definite,indirect,possible \
           --trace-children=yes --error-exitcode=1

# Built-ins only, so no external program runs under valgrind.
VG_CMDS = mysymlink f.txt l\nmyreadlink l\nmylink f.txt h\nmychmod 640 f.txt\nmyumask 077 u.txt\nmyls -F\nmydu .\nls >\nmyls -F > listing.txt\nmyreadlink nosuch 2> redir_err.txt\nmycat_bench s4k.bin c\nmycat_bench -m B -b 1024 s4k.bin one.out\nmyunlink -k k.txt\nmyunlink h\nmyunlink l
VG_DIR  = tests/tmp/valgrind

.PHONY: all clean test valgrind

all: $(TARGET)

$(TARGET): $(OBJ)
	$(CC) $(CFLAGS) -o $@ $^

# -MMD -MP: let gcc record header dependencies, so editing a header rebuilds its users
build/%.o: src/%.c | build
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

build:
	mkdir -p build

test: $(TARGET)
	bash tests/test_suite.sh

# Fails on any valgrind error or leak, or on a descriptor that a process opened
# itself and did not close (descriptors inherited from the terminal are ignored).
# The same script runs twice. Pass "mem" counts memory errors and leaks. Pass
# "fd" adds --track-fds=yes and is read only for unclosed descriptors above 2:
# since valgrind 3.24 its ERROR SUMMARY also counts fd 1/2 of a redirected child
# (opened by dup2() and closed by _exit()), which is not a leak.
# The commands come through a pipe, not "< cmds.txt": under valgrind each child
# runs __libc_freeres at exit, which rewinds a shared regular-file stdin and
# makes the shell read the script again and again.
valgrind: $(TARGET)
	@command -v $(VALGRIND) > /dev/null || { echo "valgrind is not installed" >&2; exit 1; }
	@rm -rf $(VG_DIR) && \
	for pass in mem fd; do \
	    d=$(VG_DIR)/$$pass; extra=; \
	    if [ $$pass = fd ]; then extra="--track-fds=yes --leak-check=no"; fi; \
	    mkdir -p $$d && head -c 4096 /dev/urandom > $$d/s4k.bin && \
	    echo data > $$d/f.txt && echo data > $$d/k.txt && printf '$(VG_CMDS)\n' > $$d/cmds.txt && \
	    (cd $$d && cat cmds.txt | $(VALGRIND) $(VG_FLAGS) $$extra --log-file=vg.%p.log \
	        $(CURDIR)/$(TARGET) > out.txt 2> err.txt); \
	done; \
	procs=$$(ls $(VG_DIR)/mem/vg.*.log 2> /dev/null | wc -l); \
	fprocs=$$(ls $(VG_DIR)/fd/vg.*.log 2> /dev/null | wc -l); \
	if [ "$$procs" -eq 0 ] || [ "$$fprocs" -eq 0 ]; then \
	    echo "valgrind: no log written, valgrind did not run" >&2; exit 1; fi; \
	cat $(VG_DIR)/mem/vg.*.log | grep -E 'ERROR SUMMARY: [1-9]|lost: [1-9]'; \
	errs=$$(cat $(VG_DIR)/mem/vg.*.log | grep -cE 'ERROR SUMMARY: [1-9]'); \
	fds=$$(cat $(VG_DIR)/fd/vg.*.log | awk '/Open file descriptor [0-9]+:/ { split($$0, a, "descriptor "); if (a[2] + 0 > 2) { pend = 1; next } } pend { if ($$0 !~ /inherited from parent/) c++; pend = 0 } END { print c + 0 }'); \
	echo "$$($(VALGRIND) --version): $$procs processes, $$errs with errors, $$fds unclosed descriptors (logs in $(VG_DIR))"; \
	test "$$errs" -eq 0 && test "$$fds" -eq 0

clean:
	rm -rf build $(TARGET) tests/tmp experiments/work

-include $(DEP)
