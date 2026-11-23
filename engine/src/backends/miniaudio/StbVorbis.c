// Ogg Vorbis decoding for the miniaudio backend. miniaudio decodes WAV, FLAC
// and MP3 itself and leaves Vorbis to an add-on; this is Sean Barrett's
// stb_vorbis (public domain / MIT), built in its own C file so the rest of the
// backend only sees stb_vorbis_decode_memory (see MiniaudioBackend.cpp).
#define STB_VORBIS_NO_PUSHDATA_API
#include "stb_vorbis.c"
