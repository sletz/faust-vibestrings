.DEFAULT_GOAL := help

FAUSTRS ?= faust-rs
FAUSTPROBE ?= faustprobe
FAUST ?= faust
PYTHON ?= python3
NODE ?= node
CMAKE ?= cmake
CXX ?= c++
EMCXX ?= em++
PORT ?= 8091
JOBS ?= 6
# The folders of faust that have faust/gui/UI.h, faust/gui/meta.h and faust/dsp/dsp.h
FAUST_INC_DIR ?= $(shell $(FAUST) --includedir)
FAUST_ARCH_DIR ?= $(shell $(FAUST) --archdir)
# A checkout of VibeStrings at the commit of reference/UPSTREAM_COMMIT, for the instruments and parity
VIBESTRINGS ?= build/vibestrings
# A checkout of Faust VibeReverb, where dsp/roomreverb.lib and dsp/roomtables.lib come from, for update-libs
ROOM ?= ../faust-vibereverb

BOWED = violin viola cello contrabass
PLUCKED = classical_guitar folk_guitar electric_single_coils electric_humbuckers split_coil_bass two_coil_bass slap_bass fretless_bass
INSTRUMENTS = $(BOWED) $(PLUCKED)
PROGRAMS = $(INSTRUMENTS) $(BOWED:%=%_pizz)
# The basses above a fingerboard with strings at 48 kHz and not 96: a third of the work, for the page
LIGHT = slap_bass_light fretless_bass_light
LIB = dsp/vibestrings.lib dsp/host.lib
# Short delays are copied rather than addressed (-mcd 4): the filters of the electric guitars take half the time
CPP = $(FAUSTRS) -lang cpp -double -mcd 4 -i --timeout 0 -A "$(FAUST_ARCH_DIR)" -I "$(FAUST_INC_DIR)" -I dsp -a plugin/faust-class.cpp
HANDS = plugin/third_party/vibestrings
ENGINE = $(addprefix $(HANDS)/,Hand.cpp Strings.cpp Plucked.cpp Bowed.cpp Engine.cpp) plugin/FaustStrings.cpp plugin/StringsHost.cpp
# -iquote: on a disk that ignores case, Strings.h would hide <strings.h>
INCLUDES = -iquote plugin -iquote $(HANDS) -isystem generated
# a*b + c in one step: 10 % less time
OPT = -std=c++20 -O3 -ffp-contract=fast

.PHONY: help check check-lib check-libs update-libs lib-doc diagrams check-robust cpp instruments web web-serve iplug2 plugin
.DELETE_ON_ERROR:

help:
	@printf '%s\n' \
	  'Faust VibeStrings: the Faust port of VibeStrings, physically modelled string instruments' '' \
	  '  make check         The version, every program of dsp/ compiled, the libraries (check-libs, check-lib)' \
	  '  make check-lib     dsp/vibestrings.lib: every public function documented, its Usage, Example and Test compiled and run' \
	  '  make check-libs    dsp/roomreverb.lib and dsp/roomtables.lib are those of Faust VibeReverb that libs.lock names' \
	  '  make update-libs   Take them again from ROOM=DIR, a checkout of Faust VibeReverb (default: ../faust-vibereverb)' \
	  '  make lib-doc       Rewrite docs/vibestrings.md and tests/vibestrings_tests.dsp from the documentation of the library' \
	  '  make diagrams      Redraw the two diagrams of docs/images' \
	  '  make check-robust  faustcheck: extremes, jumps, reinit, precision, pitch, clicks, long (faustcheck.json), some 5 min' \
	  '  make parity        Strings, bows, circuits, whole notes, players and halls against VibeStrings, some 1 min with -j4' \
	  '  make web           Compile the page to web/wasm (committed), with emscripten' \
	  '  make web-serve     Serve the page on http://127.0.0.1:$(PORT)/web/' \
	  '  make cpp           Write the C++ of the programs and the instruments to generated/' \
	  '  make iplug2        Download iPlug2 and the VST3 and CLAP SDKs to build/iPlug2, at pinned versions' \
	  '  make plugin        Build the plugin: build/plugin/out/FaustVibeStrings.{app,vst3,clap,component}' \
	  '  make instruments   Rewrite dsp/<instrument>.* and instruments/ from the files of VibeStrings' '' \
	  'VIBESTRINGS=DIR for parity and instruments: a checkout of VibeStrings at the commit of reference/UPSTREAM_COMMIT.' \
	  'Needs faust-rs 0.10 (the strings use ondemand) and faustprobe; for make cpp the headers of faust; for the plugin CMake and' \
	  'a C++20 compiler; for parity and instruments numpy; for check-robust: python3 -m pip install faustcheck'

check:
	$(PYTHON) scripts/version.py
	$(MAKE) check-libs
	ls dsp/*.dsp | xargs -P 6 -I{} $(FAUSTRS) --timeout 0 -I dsp {} -o /dev/null
	$(MAKE) check-lib

check-lib:
	FAUSTRS="$(FAUSTRS)" FAUSTPROBE="$(FAUSTPROBE)" FAUST="$(FAUST)" $(PYTHON) scripts/check_lib.py

# The libraries of Faust VibeReverb, copied in dsp/: libs.lock says from which commit
check-libs:
	$(PYTHON) scripts/shared_libs.py

update-libs:
	$(PYTHON) scripts/shared_libs.py $(ROOM)

lib-doc:
	FAUSTRS="$(FAUSTRS)" FAUSTPROBE="$(FAUSTPROBE)" FAUST="$(FAUST)" $(PYTHON) scripts/check_lib.py --write

diagrams:
	$(PYTHON) scripts/gen_diagrams.py

check-robust:
	for s in extremes jumps reinit precision pitch clicks long; do $(PYTHON) -m faustcheck $$s faustcheck.json || exit 1; done

# ---- C++
cpp: $(PROGRAMS:%=generated/%.cpp) generated/room.cpp generated/base.h generated/Instruments.cpp

$(PROGRAMS:%=generated/%_dsp.h) $(LIGHT:%=generated/%_dsp.h): generated/%_dsp.h: dsp/%_host.dsp dsp/%.lib $(LIB) plugin/faust-class.cpp
	@mkdir -p generated
	$(CPP) -cn $*_dsp $< -o $@

generated/room_dsp.h: dsp/room.dsp dsp/roomreverb.lib dsp/roomtables.lib plugin/faust-class.cpp
	@mkdir -p generated
	$(CPP) -cn room_dsp $< -o $@

# What every program needs from the headers of faust (dsp, UI, Meta)
generated/base.h: plugin/faust-class.cpp
	@mkdir -p generated
	@echo 'process = 0;' > generated/base.dsp
	$(CPP) -cn base generated/base.dsp -o $@

$(PROGRAMS:%=generated/%.cpp) $(LIGHT:%=generated/%.cpp) generated/room.cpp: generated/%.cpp: generated/%_dsp.h Makefile
	@printf '#define FAUSTFLOAT double\n#include <memory>\n#include "$*_dsp.h"\nnamespace faustvibestrings { std::unique_ptr<::dsp> new_$*() { return std::make_unique<::$*_dsp>(); } }\n' > $@

generated/Instruments.cpp: scripts/embed_instruments.py $(INSTRUMENTS:%=instruments/%.vsinst) music/phrases.txt
	@mkdir -p generated
	$(PYTHON) scripts/embed_instruments.py $@ $(INSTRUMENTS)

generated/Light.cpp: scripts/embed_instruments.py $(LIGHT:%=instruments/%.vsinst) music/phrases.txt
	@mkdir -p generated
	$(PYTHON) scripts/embed_instruments.py $@ $(LIGHT)

# ---- The page: one WebAssembly module per instrument, with its two programs if it is bowed, and the halls
WEB_OPT = -std=c++20 -O3 -msimd128 -DNDEBUG -Wno-unused-command-line-argument
# -O2 at the end keeps the names of the imports, which web/strings-wasm.js gives in the place of the JavaScript of Emscripten
WEB_LINK = -O2 --no-entry -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=16MB -sSTACK_SIZE=1MB -sFILESYSTEM=0 -sENVIRONMENT=worker
WEB_OBJ = $(patsubst %.cpp,build/web/%.o,$(notdir web/page.cpp $(ENGINE)))
vpath %.cpp web plugin $(HANDS) generated

build/web/%.o: %.cpp $(wildcard plugin/*.h $(HANDS)/*.h) generated/base.h
	@mkdir -p build/web
	$(EMCXX) $(WEB_OPT) $(INCLUDES) -c $< -o $@

build/web/data_%.cpp: scripts/embed_instruments.py instruments/%.vsinst music/phrases.txt
	@mkdir -p build/web
	$(PYTHON) scripts/embed_instruments.py $@ $*

define MODULE
	@mkdir -p web/wasm
	$(EMCXX) $(WEB_OPT) $(INCLUDES) $(filter-out %.h Makefile,$^) $(WEB_LINK) -o build/web/module_$*.js
	cp build/web/module_$*.wasm $@
endef
web/wasm/%.wasm: build/web/%.o build/web/data_%.cpp $(WEB_OBJ) build/web/room.o
	$(MODULE)
$(LIGHT:%_light=web/wasm/%.wasm): web/wasm/%.wasm: build/web/%_light.o build/web/data_%_light.cpp $(WEB_OBJ) build/web/room.o
	$(MODULE)
$(foreach x,$(BOWED),$(eval web/wasm/$(x).wasm: build/web/$(x)_pizz.o))

web/instruments.json: scripts/describe_wasm.mjs web/strings-wasm.js $(INSTRUMENTS:%=web/wasm/%.wasm)
	$(NODE) scripts/describe_wasm.mjs $@ $(INSTRUMENTS)

.SECONDARY:

web: web/instruments.json

web-serve:
	$(PYTHON) scripts/web_serve.py $(PORT)

# ---- Plugin
iplug2:
	scripts/fetch_iplug2.sh

plugin: cpp
	$(CMAKE) -S plugin -B build/plugin -DCMAKE_BUILD_TYPE=Release $(CMAKE_FLAGS)
	$(CMAKE) --build build/plugin --config Release --parallel $(JOBS)

instruments:
	$(PYTHON) scripts/light_basses.py $(VIBESTRINGS)
	$(PYTHON) scripts/gen_instruments.py $(VIBESTRINGS)


include tests/parity.mk
