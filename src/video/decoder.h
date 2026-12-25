#pragma once
// Decodes the game's films (Bink video and sound) with FFmpeg. After src/video of hooligans-native.
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace pc2::video {
struct FilmFormat { int width = 0, height = 0, frames = 0; double fps = 0; int sound_rate = 0, sound_channels = 0; }; // rate 0: silent

class Decoder {
public:
    // The film begins at offset in the file and may be followed by other data. The decoder has its own file handle.
    static std::unique_ptr<Decoder> open(int file, uint64_t offset, std::string& error);
    ~Decoder();
    const FilmFormat& format() const { return format_; }

    bool next();                                            // decodes the following picture; false: none is left. A damaged one repeats the last
    void rewind();
    // Sound that was read together with the pictures so far; it is a little ahead of them. Clears it.
    std::vector<int16_t> take_sound() { return std::exchange(sound_, {}); }
    // The picture in 16 bits per pixel: 5 of red, 6 (or 5) of green, 5 of blue.
    void copy(uint16_t* to, int row_pixels, bool six_bits_of_green, int scale) const; // scale 1 or 2: every pixel becomes a square
private:
    Decoder();
    struct Codec;
    std::unique_ptr<Codec> codec_;
    FilmFormat format_;
    std::vector<int16_t> sound_;
};
} // namespace pc2::video
