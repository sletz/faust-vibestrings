// The strings of the plugin beside those of VibeStrings, which have the same names: the port is in the namespace `ported`.
#pragma once
#include "Strings.h"
#define vibestrings ported
#include "../plugin/FaustStrings.h"
#undef vibestrings
