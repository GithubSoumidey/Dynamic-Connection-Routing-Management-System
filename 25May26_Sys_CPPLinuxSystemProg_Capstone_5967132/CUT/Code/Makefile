# ══════════════════════════════════════════════════════════════
#  DCRMS — Makefile
#  Targets: server_app  node_app  admin_app
# ══════════════════════════════════════════════════════════════

CXX      := g++
CXXFLAGS := -std=c++17 -Wall -Wextra -Wshadow -Wconversion -Wpedantic -pthread -I include

SRC      := src/Logger.cpp \
            src/AuthenticationManager.cpp \
            src/DataManager.cpp \
            src/Engines.cpp

all: server_app node_app admin_app

server_app: $(SRC) src/server_app.cpp
	$(CXX) $(CXXFLAGS) -o $@ $^

node_app: $(SRC) src/node_app.cpp
	$(CXX) $(CXXFLAGS) -o $@ $^

admin_app: $(SRC) src/admin_app.cpp
	$(CXX) $(CXXFLAGS) -o $@ $^

clean:
	rm -f server_app node_app admin_app
	rm -f storage/*.dat storage/*.conf

.PHONY: all clean
