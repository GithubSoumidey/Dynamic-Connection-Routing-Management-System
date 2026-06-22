# ══════════════════════════════════════════════════════════════════════
#  DCRMS Makefile
#  Targets: all | server | client | profiler | run_server | profile | clean
# ══════════════════════════════════════════════════════════════════════

CXX      := g++
CXXFLAGS := -std=c++17 -Wall -Wextra -pthread
INCLUDES := -Iinclude

# ── Release build ─────────────────────────────────────────────────────
REL_FLAGS := -O2

# ── Profiling build (gprof instrumentation) ───────────────────────────
PROF_FLAGS := -O2 -pg -g

# ── Debug build ───────────────────────────────────────────────────────
DBG_FLAGS := -O0 -g -fsanitize=address,undefined

BIN_DIR  := bin
OBJ_DIR  := obj

SERVER_SRC  := src/server.cpp
CLIENT_SRC  := src/client.cpp
PROFILER_SRC := tools/profiler.cpp

SERVER_BIN  := $(BIN_DIR)/dcrms_server
CLIENT_BIN  := $(BIN_DIR)/dcrms_client
PROFILER_BIN := $(BIN_DIR)/dcrms_profiler
PROFILER_PROF_BIN := $(BIN_DIR)/dcrms_profiler_pg

.PHONY: all server client profiler debug clean \
        dirs run_server profile gprof_report help

all: dirs server client profiler

# ── Binary targets ────────────────────────────────────────────────────
server: dirs
	$(CXX) $(CXXFLAGS) $(REL_FLAGS) $(INCLUDES) $(SERVER_SRC) -o $(SERVER_BIN)
	@echo "  [OK] $(SERVER_BIN)"

client: dirs
	$(CXX) $(CXXFLAGS) $(REL_FLAGS) $(INCLUDES) $(CLIENT_SRC) -o $(CLIENT_BIN)
	@echo "  [OK] $(CLIENT_BIN)"

profiler: dirs
	$(CXX) $(CXXFLAGS) $(REL_FLAGS) $(INCLUDES) $(PROFILER_SRC) -o $(PROFILER_BIN)
	@echo "  [OK] $(PROFILER_BIN)"

# ── Debug build (ASan + UBSan) ────────────────────────────────────────
debug: dirs
	$(CXX) $(CXXFLAGS) $(DBG_FLAGS) $(INCLUDES) $(SERVER_SRC) -o $(BIN_DIR)/dcrms_server_dbg
	$(CXX) $(CXXFLAGS) $(DBG_FLAGS) $(INCLUDES) $(CLIENT_SRC) -o $(BIN_DIR)/dcrms_client_dbg
	@echo "  [OK] debug binaries built with ASan+UBSan"

# ── gprof instrumented profiler binary ───────────────────────────────
profiler_pg: dirs
	$(CXX) $(CXXFLAGS) $(PROF_FLAGS) $(INCLUDES) $(PROFILER_SRC) -o $(PROFILER_PROF_BIN)
	@echo "  [OK] $(PROFILER_PROF_BIN) (gprof instrumented)"

# ── Directory setup ───────────────────────────────────────────────────
dirs:
	@mkdir -p $(BIN_DIR) $(OBJ_DIR) data logs

# ── Run helpers ───────────────────────────────────────────────────────
run_server: server
	@echo "Starting DCRMS server on port 9900 with 8 workers..."
	./$(SERVER_BIN) 9900 8

run_client: client
	@echo "Starting DCRMS client..."
	./$(CLIENT_BIN) 127.0.0.1 9900

# ── Profiling: runs profiler, then (if pg binary exists) gprof ────────
profile: profiler
	@echo "═══ Running DCRMS Profiler ═══"
	./$(PROFILER_BIN) 127.0.0.1 9900 20 200 4

gprof_report: profiler_pg
	@echo "Run profiler_pg first to generate gmon.out, then:"
	@echo "  ./$(PROFILER_PROF_BIN) 127.0.0.1 9900 20 200 4"
	@echo "  gprof $(PROFILER_PROF_BIN) gmon.out > profiling_report.txt"
	@echo "  cat profiling_report.txt"

# ── Clean ─────────────────────────────────────────────────────────────
clean:
	rm -rf $(BIN_DIR) $(OBJ_DIR)
	@echo "  [OK] cleaned build artifacts"

clean_data:
	rm -f data/registry.db logs/*.log logs/*.txt
	@echo "  [OK] cleaned data and logs"

# ── Help ──────────────────────────────────────────────────────────────
help:
	@echo ""
	@echo "  DCRMS Build Targets"
	@echo "  ─────────────────────────────────────────"
	@echo "  make all          - Build server, client, profiler"
	@echo "  make server       - Build server only"
	@echo "  make client       - Build client only"
	@echo "  make profiler     - Build profiler tool"
	@echo "  make debug        - Build with ASan + UBSan"
	@echo "  make profiler_pg  - Build gprof-instrumented profiler"
	@echo "  make run_server   - Build & run server (port 9900)"
	@echo "  make run_client   - Build & run client"
	@echo "  make profile      - Build & run profiler benchmark"
	@echo "  make gprof_report - Instructions for gprof profiling"
	@echo "  make clean        - Remove build artifacts"
	@echo "  make clean_data   - Remove data files and logs"
	@echo ""