// Compiles the SoundFont synth. stb_vorbis comes first, so that it can read compressed samples.
// Kept apart from miniaudio, because stb_vorbis defines macros that break the Windows headers.
#include "stb/stb_vorbis.c"

#define TSF_IMPLEMENTATION
#include "tsf/tsf.h"
