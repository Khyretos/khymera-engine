# khy/MediaInfo.h

What a sound or picture file is, read from its header alone (nothing decoded): the editor's Inspector tables for a sound (codec, sample rate, channels, bit rate, length, file type) and a picture (format, size, bit depth, alpha, mip levels), E4 of Kees's b68 editor review.

- `struct SoundFileInfo`: What a sound file holds, read from its header (the Inspector's file facts): format, rate, channels, length.
- `struct ImageFileInfo`: What a picture file holds, read from its header (the Inspector's file facts): format, size, channels.
- `SoundFileInfo readSoundInfo(const std::vector<uint8_t>& bytes)`: From the file's bytes (the whole file or at least its start; Ogg and MP3 need the end or the whole file for length).
- `ImageFileInfo readImageInfo(const std::vector<uint8_t>& bytes)`: the same for a picture
