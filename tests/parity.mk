# The same messages played by VibeStrings and by the engine with Faust strings
HEADERS = $(wildcard plugin/*.h) $(wildcard $(HANDS)/*.h) generated/base.h

build/obj/%.o: generated/%.cpp
	@mkdir -p build/obj
	$(CXX) $(OPT) $(INCLUDES) -w -c $< -o $@

build/obj/%.o: plugin/%.cpp $(HEADERS)
	@mkdir -p build/obj
	$(CXX) $(OPT) $(INCLUDES) -Wall -Wextra -c $< -o $@

build/obj/%.o: $(HANDS)/%.cpp $(HEADERS)
	@mkdir -p build/obj
	$(CXX) $(OPT) $(INCLUDES) -Wall -Wextra -c $< -o $@

ENGINE_OBJ = $(patsubst %.cpp,build/obj/%.o,$(notdir $(ENGINE)) Instruments.cpp $(PROGRAMS:%=%.cpp) room.cpp)

# The offline player of VibeStrings, on this engine: it has one thread, and is always precise
build/play: $(VIBESTRINGS)/cpp/tools/play_instrument.cpp $(ENGINE_OBJ)
	sed 's/, threads, precise)/)/' $< > build/play.cpp
	$(CXX) $(OPT) $(INCLUDES) -w build/play.cpp $(ENGINE_OBJ) -o $@

# The same hands, whose slurs all have their usual times and shares instead of drawing them: those of the player in Faust
build/usual/Bowed.cpp: $(HANDS)/Bowed.cpp
	@mkdir -p build/usual
	sed -E 's/(kGlideSpread|kEaseSpread) = [0-9.]+;/\1 = 0.0;/' $< > $@
	test `grep -cE '(kGlideSpread|kEaseSpread) = 0.0;' $@` -eq 2

build/usual/Bowed.o: build/usual/Bowed.cpp $(HEADERS)
	$(CXX) $(OPT) $(INCLUDES) -w -c $< -o $@

build/play_usual: build/play build/usual/Bowed.o
	$(CXX) $(OPT) $(INCLUDES) -w build/play.cpp $(filter-out build/obj/Bowed.o,$(ENGINE_OBJ)) build/usual/Bowed.o -o $@

# VibeStrings itself, with a kernel that measures the tension over the last period (tests/true_window.py says what else)
UP = $(VIBESTRINGS)/cpp
UPINC = -I$(UP)/engine -I$(UP)/adapters
UPOBJ = $(patsubst $(UP)/engine/%.cpp,build/up/%.o,$(wildcard $(UP)/engine/*.cpp))

build/true/%.cpp: tests/true_window.py $(UP)/engine/%.cpp
	@mkdir -p build/true
	$(PYTHON) tests/true_window.py $(UP)/engine build/true

build/up/StringKernel.o build/up/Strings.o: build/up/%.o: build/true/%.cpp
	@mkdir -p build/up
	$(CXX) $(OPT) $(UPINC) -w -c $< -o $@

build/up/%.o: $(UP)/engine/%.cpp
	@mkdir -p build/up
	$(CXX) $(OPT) $(UPINC) -w -c $< -o $@

build/play_original: $(UP)/tools/play_instrument.cpp $(UPOBJ)
	$(CXX) $(OPT) $(UPINC) -w $^ -o $@

# The port beside it in one program, for the calls of the strings alone: it is in the namespace `ported` there
PORTOBJ = $(patsubst %,build/ported/%.o,FaustStrings Strings Instruments Hand Plucked Bowed Engine StringsHost)
PORTED = $(CXX) $(OPT) $(INCLUDES) -w -Dvibestrings=ported

build/ported/%.o: plugin/%.cpp $(HEADERS)
	@mkdir -p build/ported
	$(PORTED) -c $< -o $@
build/ported/%.o: $(HANDS)/%.cpp $(HEADERS)
	@mkdir -p build/ported
	$(PORTED) -c $< -o $@
build/ported/%.o: generated/%.cpp $(HEADERS)
	@mkdir -p build/ported
	$(PORTED) -c $< -o $@

build/compare_%: tests/compare_%.cpp tests/ported.h $(UPOBJ) $(PORTOBJ) $(PROGRAMS:%=build/obj/%.o) build/obj/room.o
	$(CXX) $(OPT) $(UPINC) -isystem generated -Wall -Wextra $< $(UPOBJ) $(PORTOBJ) $(PROGRAMS:%=build/obj/%.o) build/obj/room.o -o $@

# The two basses of the page, against VibeStrings with the same strings at 48 kHz (scripts/light_basses.py)
build/compare_light: tests/compare_strings.cpp tests/ported.h $(UPOBJ) $(PORTOBJ:%/Instruments.o=%/Light.o) $(LIGHT:%=build/obj/%.o) build/obj/room.o
	$(CXX) $(OPT) $(UPINC) -isystem generated -Wall -Wextra $(filter-out %.h,$^) -o $@

$(LIGHT:%=build/light/%.vsinst): scripts/light_basses.py
	$(PYTHON) $< $(VIBESTRINGS)

build/room_original: tests/room_original.cpp $(UPOBJ)
	$(CXX) $(OPT) $(UPINC) $^ -o $@

build/room_port: tests/room_port.cpp generated/room_dsp.h
	$(CXX) $(OPT) -isystem generated $< -o $@

# The host of the plugin and of the page, offline: the phrase of an instrument in a hall
build/render: tests/render.cpp $(ENGINE_OBJ)
	$(CXX) $(OPT) $(INCLUDES) -Wall -Wextra $^ -o $@

# The same for the two basses of the page, whose strings are at 48 kHz
LIGHT_OBJ = $(filter-out build/obj/Instruments.o $(PROGRAMS:%=build/obj/%.o),$(ENGINE_OBJ)) build/obj/Light.o $(LIGHT:%=build/obj/%.o)
build/render_light: tests/render.cpp $(LIGHT_OBJ)
	$(CXX) $(OPT) $(INCLUDES) -Wall -Wextra $^ -o $@
build/play_light: build/play $(LIGHT_OBJ)
	$(CXX) $(OPT) $(INCLUDES) -w build/play.cpp $(LIGHT_OBJ) -o $@

# The circuit of the electric instruments alone
ELECTRICS = electric_single_coils electric_humbuckers split_coil_bass two_coil_bass slap_bass fretless_bass
build/circuits/%/circuit_program.h: dsp/%_circuit.dsp dsp/%.lib $(LIB) plugin/faust-class.cpp
	@mkdir -p $(@D)
	$(CPP) -cn circuit_program $< -o $@

build/circuit_%: tests/compare_circuit.cpp build/circuits/%/circuit_program.h $(UPOBJ)
	$(CXX) $(OPT) -isystem build/circuits/$* $(UPINC) -Wall -Wextra $< $(UPOBJ) -o $@

# ---- Everything above, compared: each program says what is too far, and fails
THEIRS = $(VIBESTRINGS)/instruments
.PHONY: parity parity-strings parity-bow parity-circuit parity-notes parity-players parity-room parity-page
parity: parity-strings parity-bow parity-circuit parity-notes parity-players parity-room parity-page
	@echo 'The port follows VibeStrings'

parity-strings: build/compare_strings build/compare_light $(LIGHT:%=build/light/%.vsinst)
	@for i in $(PLUCKED); do echo "== $$i"; build/compare_strings $(THEIRS)/$$i.vsinst instruments/$$i.vsinst || exit 1; done
	@for i in $(LIGHT); do echo "== $$i"; build/compare_light build/light/$$i.vsinst instruments/$$i.vsinst || exit 1; done
	@for i in $(BOWED); do echo "== $$i, pizzicato"; build/compare_strings $(THEIRS)/$$i.vsinst instruments/$$i.vsinst pizz || exit 1; done

parity-bow: build/compare_bow
	@for i in $(BOWED); do build/compare_bow $(THEIRS)/$$i.vsinst instruments/$$i.vsinst || exit 1; done

parity-circuit: $(ELECTRICS:%=build/circuit_%)
	@for i in $(ELECTRICS); do echo "== $$i"; build/circuit_$$i $(THEIRS)/$$i.vsinst || exit 1; done

parity-notes: build/play build/play_light build/play_original
	$(PYTHON) tests/compare_notes.py build/play_original build/play $(VIBESTRINGS)
	$(PYTHON) tests/compare_notes.py build/play_original build/play_light $(VIBESTRINGS) $(LIGHT)

parity-players: build/play build/play_usual
	$(PYTHON) tests/compare_players.py $(FAUSTPROBE) build/play build/play_usual

parity-room: build/room_original build/room_port
	$(PYTHON) tests/compare_room.py build/room_original build/room_port

# The page against the plugin
parity-page: build/render build/render_light
	$(NODE) tests/compare_page.mjs build/render build/render_light $(LIGHT:%_light=%)

# Not a test: the bowed instruments next to those of faust-violin, a checkout of which is in FAUST_VIOLIN (docs/faust-violin.md)
FAUST_VIOLIN ?= ../faust-violin
.PHONY: compare-violin
compare-violin: build/play
	$(PYTHON) tests/compare_violin.py $(FAUSTPROBE) build/play $(FAUST_VIOLIN)
