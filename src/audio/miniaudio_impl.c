// Compilation unit for miniaudio (single-file library), with the decoder of OGG files that comes
// with it: stb_vorbis by Sean Barrett (public domain).
#ifdef _MSC_VER
#pragma warning(disable : 4244 4245 4456 4457 4701 4703)
#endif
#define STB_VORBIS_HEADER_ONLY
#include "extras/stb_vorbis.c"

#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"

#undef STB_VORBIS_HEADER_ONLY
#include "extras/stb_vorbis.c"
