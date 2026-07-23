# PCBForge — Prompt → PCB Platform

Describe a board in plain English and get back a **schematic (`.kicad_sch`)**, a
**bill of materials with real part numbers**, a **netlist**, an **electrical
rule check**, and an automatic **verification pass** — all from one prompt.

This repository began as a KiCad schematic **parser / netlist analyzer**. That
engine is now the *verification backbone* of a full generation pipeline:

```
prompt ─▶ requirements ─▶ topology composition ─▶ Design IR ─▶ schematic (.kicad_sch)
                                    │                     │
                             component DB            ERC + BOM + netlist
                          (real MPNs, fab rules)          │
                                                          ▼
                              legacy parser + net-resolver  ◀── round-trip verify
```

The generator writes a schematic; the original parser reads it straight back and
the net-resolver reconstructs the nets. If the reconstructed nets match the
design, the board is **verified** — a genuine closed loop.

---

## What's included

| Layer | Location | Description |
|-------|----------|-------------|
| Prompt understanding | `engine/requirements.*` | Free text → structured `Requirements` (deterministic keyword engine; LLM-pluggable) |
| Design brain | `engine/generator.*` | Composes reusable topologies (LDO, decoupling, LED, USB-C, ESP32 core, pull-ups…) into a `Design` |
| Design IR | `engine/design.h` | Canonical, writable representation of components + nets + pins |
| Component database | `db/` + `engine/component_db.*` | Vendored **PCB-AI-Database** (SQLite). Resolves every passive to a real MPN; supplies fab rules; stores the topology catalogue |
| Schematic writer | `engine/schematic_writer.*` | `Design` → valid KiCad 7 `.kicad_sch` (label-based connectivity) |
| Verification | `engine/erc.*` + `pcbforge_cli.cpp` | ERC over the IR, plus round-trip parse/net-resolve of the generated schematic |
| Exporters | `engine/design_export.*` | JSON (web), BOM CSV, KiCad netlist |
| Legacy analysis pipeline | `lexer/parser/interpreter/net_resolver` | Original `.kicad_sch` reader — reused for verification and the `parse` command |
| Web platform | `web/` | Node.js/Express API + modern single-page UI |

### Database integration (PCB-AI-Database)

The [PCB-AI-Database](https://github.com/mananvyas2003/PCB-AI-Database) SQLite
catalogue is vendored under `db/` and compiled directly into the engine:

- **Parts / FabRules** — used as-is through the original C API (`db.c`,
  `catalogue.c`) and seeded with E24 resistors + E6 capacitors + a JLCPCB
  2-layer fab rule.
- **Topologies / TopologyComponents / TopologyNodes / TopologyConnections** —
  the schema defined these but shipped no CRUD. `engine/component_db.cpp` adds
  it (via a new `DB_RawHandle` accessor) and seeds the topology catalogue the
  generator composes from. Query it at `GET /api/topologies`.

Every resistor/capacitor on the generated BOM is a real catalogue MPN
(e.g. `RES-0603-4K7`, `CAP-0603-104`).

---

## Build

**Toolchain** (already present on the dev machine): MinGW-w64 `g++`/`gcc`
(C++17), Node.js + npm. No Visual Studio / .NET / CMake required.

### 1. Native engine

```bash
# one-time: compile the C sources (SQLite amalgamation + DB) with gcc
gcc -O2 -c db/sqlite3.c -o db/sqlite3.o -DSQLITE_THREADSAFE=0 -DSQLITE_OMIT_LOAD_EXTENSION
gcc -O2 -c db/db.c        -o db/db.o        -Idb
gcc -O2 -c db/catalogue.c -o db/catalogue.o -Idb

# build the engine (C++)
g++ -std=c++17 -O2 -I. -Iengine -Idb \
    pcbforge_cli.cpp engine/*.cpp \
    lexer.cpp parser.cpp interpreter.cpp net_resolver.cpp \
    db/sqlite3.o db/db.o db/catalogue.o -o pcbforge.exe
```

Or simply `make` (a `Makefile` is provided for MinGW).

### 2. Web platform

```bash
cd web
npm install
npm start        # http://localhost:3000
```

Open <http://localhost:3000>, type a prompt, and click **Generate PCB**.

---

## CLI usage

```bash
# Generate a design (writes board.kicad_sch, board.bom.csv, board.net)
pcbforge generate --prompt "ESP32 IoT node with USB-C power and a BME280 over I2C" --out board

# Analyze an existing schematic (reuses the original parser + net resolver)
pcbforge parse ESP32_Status_Monitor.kicad_sch

# Component database
pcbforge db seed          # ensure parts/fab/topologies are seeded
pcbforge db topologies    # list the circuit-template catalogue
```

`generate` emits a single JSON document containing the requirements
interpretation, components, nets, notes, fab profile, ERC report, embedded
artifacts, and the round-trip verification result.

---

## Supported prompt archetypes (today)

- **ESP32 IoT node** — USB-C/header power, 3.3V LDO, EN/BOOT strapping + buttons,
  decoupling, status LED, optional I2C pull-ups + sensor.
- **Power supply** — Vin→Vout LDO with bulk/output caps, input & output headers,
  power LED.
- **LED board** — N indicator LEDs with current-limiting resistors.
- **RP2040 / ATmega328P / STM32** — MCU core with power, decoupling, LED.
- **Generic** — power rails + decoupling + indicator.

Each archetype resolves real parts from the database and passes ERC +
round-trip verification.

---

## Roadmap (remaining toward full commercial coverage)

1. **PCB layout** — placement + routing (integrate KiCad `pcbnew` Python API or
   FreeRouting) and Gerber/drill/pick-and-place export.
2. **LLM requirements extractor** — drop-in replacement for the keyword engine,
   filling the same `Requirements` struct.
3. **Richer topology library** — buck converters, motor drivers, RF matching,
   more MCUs and sensors, sourced from the DB `Topologies` tables.
4. **Symbol fidelity** — embed full KiCad standard-library symbols for
   pixel-perfect schematics.

---

## Note on the old servers

The previous `WebDashboard/` (ASP.NET) and the native Winsock `web_dashboard.h`
server are **superseded** by `web/` (Node). The ASP.NET path was also broken
(it invoked `parsernewb.exe --stream`, a mode the binary never implemented) and
cannot build on this machine (no .NET SDK). See `WebDashboard/DEPRECATED.md`.
