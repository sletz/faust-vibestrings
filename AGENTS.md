# Agent instructions for faust-vibestrings

The Faust port of [VibeStrings](https://github.com/pemaceelectro-cmd/vibestrings), at the commit of
`reference/UPSTREAM_COMMIT`. `README.md` describes it, `docs/port.md` says how it was checked and what differs.

- `dsp/vibestrings.lib` is the DSP, a documented library; `dsp/<instrument>.lib` holds the numbers of an instrument,
  `dsp/<instrument>.dsp` plays it alone, `dsp/<instrument>_host.dsp` is what the plugin and the page run.
- `dsp/roomreverb.lib` and `dsp/roomtables.lib` are copies of those of faust-vibereverb, at the commit of `libs.lock`. Never change
  them here: a correction goes to faust-vibereverb, then `make update-libs` takes them again. `make check-libs` compares them.
- `plugin/StringsHost.h` is the host of both the plugin and the page (`web/page.cpp`): there is one, in C++.
- `make help` lists the commands. `instruments/` and `dsp/<instrument>.*` are generated from the original
  (`make instruments`), `docs/vibestrings.md` and `tests/vibestrings_tests.dsp` from the library (`make lib-doc`),
  `web/wasm/` by `make web`: all are committed. `generated/` and `build/` never are.

## Rules

1. **The C++ of VibeStrings is the reference**, with the corrections of `tests/true_window.py`. A change of `dsp/` runs
   `make check`, `make check-robust`, `make web` and `make -j4 parity`. Bounds are not loosened to pass; a deliberate
   departure goes into *What differs* of `docs/port.md`.
2. **The rate is that of the numbers**: 96 kHz, 48 kHz for the classical guitar. The hosts convert.
3. **Double precision** for the strings, single for the halls. The strings must also hold in single
   (`faustcheck precision`).
4. **`tests/*-baseline.json`** accept a deviation of faustcheck only with its reason, written by hand.
5. **Speed is measured**, against the version before, before anything is written differently for it.
6. **The Faust libraries first.** A block that exists in them is called, not written again. One written here has its
   reason next to it: a result the libraries do not give, or a cost, measured.
7. **An outer signal enters an `ondemand` block as an argument**: inside, a definition is computed again in the time of
   the block.
8. The version is that of `scripts/version.py`; `CHANGELOG.md` has a section for it. A tag `vX.Y.Z` makes GitHub build and
   publish the release (`.github/workflows/plugins.yml`).
