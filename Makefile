# Dune 2: Second Harvest. See README.md.
#
#   make            build build/app/dune2 (the launcher with Classic and
#                   Enhanced) and build/app/enhanced (Enhanced by itself)
#   make run        build and start the launcher; make run-enhanced the other
#   make test       the quick checks: ctest and the regression kind, some minutes
#   make test-all   every check, before a push
#   make package    the Windows program, checked, as a .zip with its licences in
#                   build/package. From WSL, with MSYS2 (tools/make_package.py)
#   make original   what the checks against the original need: both versions of
#                   DUNE2.EXE built from src/ with their link maps, and the
#                   game folder of v1.07. Needs binaries/, DOSBox and Borland C++
#   make listings   Borland's assembly listings, for tests/native/lower/order_check.py
#
#   DOS_TOOLCHAIN   folder that holds BC/, Borland C++ 3.1 (default: toolchain/)
#   DOSBOX          the emulator (default: dosbox)
PYTHON ?= python3
BUILD ?= build/app
DOS_TOOLCHAIN ?= $(CURDIR)/toolchain
DOSBOX ?= $(or $(shell command -v dosbox),dosbox)
export DOS_TOOLCHAIN DOSBOX
export PYTHONPATH := $(CURDIR)/tools$(if $(PYTHONPATH),:$(PYTHONPATH))

.PHONY: all configure run run-enhanced test test-all package original game-files listings clean

all: configure
	cmake --build $(BUILD)

configure:
	cmake -S src/native -B $(BUILD) -G Ninja -DCMAKE_BUILD_TYPE=Release $(CMAKE_OPTIONS)

run: all
	$(BUILD)/dune2

run-enhanced: all
	$(BUILD)/enhanced

test: all
	ctest --test-dir $(BUILD) --output-on-failure -j 8
	$(PYTHON) tests/native/dos/run_all.py --quick

test-all: all original
	ctest --test-dir $(BUILD) --output-on-failure -j 8
	$(PYTHON) tests/native/dos/run_all.py

package:
	$(PYTHON) tools/make_package.py

ORIGINAL_SOURCES := $(shell find src/dune2 src/dune2-v107 -type f)

original: game-files build/original/v100/DUNE2.MAP build/original/v107/DUNE2.MAP

# The two programs come out of the archive, v1.07 out of the official patch.
game-files:
	test -f binaries/game-v1.0/DUNE2.EXE -a -f binaries/game-v1.0/SETUP.EXE || \
	  unzip -n -j binaries/*_DOS_EN.zip '*/DUNE2.EXE' '*/SETUP.EXE' -d binaries/game-v1.0
	$(PYTHON) tools/dune2_v107_files.py --dosbox "$(DOSBOX)"

# The build refuses to go on when the program is not the original byte for byte.
build/original/v100/DUNE2.MAP: $(ORIGINAL_SOURCES)
	rm -rf build/original/v100
	$(PYTHON) tools/build_dune2.py v1.0 --work build/original/v100

build/original/v107/DUNE2.MAP: $(ORIGINAL_SOURCES)
	rm -rf build/original/v107
	$(PYTHON) tools/build_dune2.py v1.07 --work build/original/v107

listings: original
	$(PYTHON) tools/dune2_port_asm.py --build
	$(PYTHON) tools/dune2_port_asm.py --version v107 --build

clean:
	rm -rf build/app
