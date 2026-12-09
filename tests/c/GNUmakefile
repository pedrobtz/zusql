# The vendored libpg_query and zusql's R-free layer (src/zusql_common.c,
# src/zusql_pg.c), built with no R include path, so a glue file that
# includes R fails here (design D9); test_vendor over libpg_query's own
# fixtures, and test_glue over the layer. GNU make: the name says so, GNU
# make reads it by default, and R CMD check's portability scan of files
# named Makefile, which is about the package's own build, skips it.
#
#   make -C tests/c check                       # cc, -O2
#   make -C tests/c check CC=clang CFLAGS='-O1 -g -fsanitize=address,undefined'
#   make -C tests/c mutation CC="$MULL_CC" CFLAGS=-g   # test_glue only
#
# tests/testthat/test-vendor.R runs `check` with R's own compiler and
# flags: R's Makeconf and the user's Makevars come first on the command
# line, as R CMD INSTALL reads them, and BUILD is a temporary directory.
# .github/workflows/mutation.yaml runs `mutation` under Mull, which runs
# test_glue with no arguments, so the fixtures directory is compiled into
# it; CFLAGS=-g there, because -O2 would come after Mull's -O0 and win.
#
# The object list and include paths are src/Makevars', so the build is the
# package's; -DNDEBUG is R's. Upstream's -f, -W and -O flags are not used
# (D18): the fixtures must pass without them, under the sanitizers too.

SRC = ../../src
BUILD = build
FIXTURES = ../testthat/fixtures/libpg_query
CC ?= cc
CFLAGS ?= -O2

include $(SRC)/Makevars

# src/Makevars' paths are relative to src/.
TEST_INCLUDES = -I$(SRC) $(patsubst -I%,-I$(SRC)/%,$(LIBPG_QUERY_INCLUDES))
ifeq ($(OS),Windows_NT)
TEST_CPPFLAGS = -DNDEBUG $(TEST_INCLUDES) \
	-I$(SRC)/vendor/libpg_query/src/postgres/include/port/win32
TEST_LIBS = -lm
EXE = .exe
else
TEST_CPPFLAGS = -DNDEBUG $(TEST_INCLUDES) -DPGDLLEXPORT=
TEST_LIBS = -lm -lpthread
EXE =
endif

OBJS = $(addprefix $(BUILD)/,$(LIBPG_QUERY_OBJECTS) zusql_common.o zusql_pg.o)
TEST = $(BUILD)/test_vendor$(EXE)
GLUE = $(BUILD)/test_glue$(EXE)
HEADERS = harness.h $(SRC)/zusql_common.h $(SRC)/zusql_pg.h

.PHONY: check mutation clean

check: $(TEST) $(GLUE)
	$(TEST) $(FIXTURES) $(BUILD)
	$(GLUE) $(FIXTURES)

mutation: $(GLUE)

$(TEST): $(BUILD)/test_vendor.o $(OBJS)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(BUILD)/test_vendor.o $(OBJS) $(TEST_LIBS)

$(GLUE): $(BUILD)/test_glue.o $(OBJS)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(BUILD)/test_glue.o $(OBJS) $(TEST_LIBS)

$(BUILD)/test_vendor.o: test_vendor.c $(HEADERS)
	@mkdir -p $(@D)
	$(CC) $(TEST_CPPFLAGS) $(CPPFLAGS) $(CFLAGS) -c test_vendor.c -o $@

# Only here is the fixtures directory a string macro: Mull re-reads the
# command lines of the files it mutates, and this is not one of them.
$(BUILD)/test_glue.o: test_glue.c $(HEADERS)
	@mkdir -p $(@D)
	$(CC) $(TEST_CPPFLAGS) -DZUSQL_FIXTURES='"$(abspath $(FIXTURES))"' $(CPPFLAGS) $(CFLAGS) \
	  -c test_glue.c -o $@

$(BUILD)/zusql_common.o $(BUILD)/zusql_pg.o: $(SRC)/zusql_common.h $(SRC)/zusql_pg.h

$(BUILD)/%.o: $(SRC)/%.c
	@mkdir -p $(@D)
	$(CC) $(TEST_CPPFLAGS) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

clean:
	rm -rf build
