# ============================================================================
#  PCBForge build (MinGW-w64 / g++ + gcc)
#  Produces: pcbforge.exe  (prompt -> PCB generation + schematic analysis)
#
#  Usage:
#    make            # build everything
#    make clean      # remove objects and binary
# ============================================================================

CXX      := g++
CC       := gcc
CXXFLAGS := -std=c++17 -O2 -I. -Iengine -Idb
CFLAGS   := -O2 -Idb -DSQLITE_THREADSAFE=0 -DSQLITE_OMIT_LOAD_EXTENSION

# C sources (vendored component database + SQLite amalgamation)
C_OBJS  := db/sqlite3.o db/db.o db/catalogue.o

# C++ engine + reused legacy analysis pipeline
CXX_SRCS := pcbforge_cli.cpp \
            engine/requirements.cpp \
            engine/component_db.cpp \
            engine/generator.cpp \
            engine/schematic_writer.cpp \
            engine/erc.cpp \
            engine/design_export.cpp \
            lexer.cpp \
            parser.cpp \
            interpreter.cpp \
            net_resolver.cpp

CXX_OBJS := $(CXX_SRCS:.cpp=.o)

TARGET := pcbforge.exe

all: $(TARGET)

$(TARGET): $(CXX_OBJS) $(C_OBJS)
	$(CXX) $(CXXFLAGS) $(CXX_OBJS) $(C_OBJS) -o $@

%.o: %.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

db/sqlite3.o: db/sqlite3.c
	$(CC) $(CFLAGS) -c $< -o $@

db/db.o: db/db.c
	$(CC) $(CFLAGS) -c $< -o $@

db/catalogue.o: db/catalogue.c
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	del /q $(subst /,\,$(CXX_OBJS)) $(TARGET) 2>nul || true

.PHONY: all clean
