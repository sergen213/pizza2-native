#include "video/decoder.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include "core/log.h"
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/pixdesc.h>
}

namespace pc2::video {
namespace {
std::string av_error(int code) { char text[AV_ERROR_MAX_STRING_SIZE]{}; av_strerror(code, text, sizeof text); return text; }

// Part of a file, for FFmpeg.
struct Source {
    int file = -1;
    int64_t begin = 0, size = 0, at = 0;
    ~Source() { if (file >= 0) ::close(file); }
    static int read(void* self, uint8_t* to, int bytes) {
        auto& s = *static_cast<Source*>(self);
        const ssize_t n = ::pread(s.file, to, size_t(std::min<int64_t>(bytes, s.size - s.at)), s.begin + s.at);
        if (n <= 0) return n < 0 ? AVERROR(errno) : AVERROR_EOF;
        s.at += n;
        return int(n);
    }
    static int64_t seek(void* self, int64_t to, int how) {
        auto& s = *static_cast<Source*>(self);
        if (how & AVSEEK_SIZE) return s.size;
        const int64_t from = (how & ~AVSEEK_FORCE) == SEEK_SET ? 0 : (how & ~AVSEEK_FORCE) == SEEK_CUR ? s.at : s.size;
        return s.at = std::clamp<int64_t>(from + to, 0, s.size);
    }
};

// The colours of the original decoder, exactly: BT.601 in studio range, every term cut off to a whole number.
struct Colours {
    std::array<int16_t, 256> light, red_v, green_u, green_v, blue_u;
    constexpr Colours() {
        for (int i = 0; i < 256; ++i) {
            const int c = i - 128;
            light[size_t(i)] = int16_t(std::max(i - 16, 0) * 1164382 / 1000000);
            red_v[size_t(i)] = int16_t(c * 15960 / 10000);
            green_u[size_t(i)] = int16_t(-(c * 3917 / 10000));
            green_v[size_t(i)] = int16_t(-(c * 8130 / 10000));
            blue_u[size_t(i)] = int16_t(c * 20173 / 10000);
        }
    }
};
constexpr Colours kColours;
} // namespace

struct Decoder::Codec {
    Source source;
    AVIOContext* io = nullptr;
    AVFormatContext* input = nullptr;
    AVCodecContext* picture = nullptr;
    AVCodecContext* sound = nullptr;
    int picture_stream = -1, sound_stream = -1;
    AVPacket* packet = av_packet_alloc();
    AVFrame* frame = av_frame_alloc();
    AVFrame* shown = av_frame_alloc();              // the newest picture

    ~Codec() {
        av_frame_free(&frame);
        av_frame_free(&shown);
        av_packet_free(&packet);
        avcodec_free_context(&picture);
        avcodec_free_context(&sound);
        avformat_close_input(&input);
        if (io) { av_freep(&io->buffer); avio_context_free(&io); }
    }
    AVCodecContext* open_codec(int stream, std::string& error) {
        const AVCodecParameters& p = *input->streams[stream]->codecpar;
        const AVCodec* const codec = avcodec_find_decoder(p.codec_id);
        if (!codec) { error = std::string("FFmpeg has no decoder for ") + avcodec_get_name(p.codec_id); return nullptr; }
        AVCodecContext* c = avcodec_alloc_context3(codec);
        avcodec_parameters_to_context(c, &p);
        c->thread_count = 1;                        // a packet gives its picture at once
        if (const int r = avcodec_open2(c, codec, nullptr); r < 0) { error = av_error(r); avcodec_free_context(&c); }
        return c;
    }
    void add_sound(std::vector<int16_t>& to) {
        if (avcodec_send_packet(sound, packet) < 0) return;
        while (avcodec_receive_frame(sound, frame) == 0) {
            const int channels = frame->ch_layout.nb_channels;
            const bool planar = av_sample_fmt_is_planar(AVSampleFormat(frame->format));
            for (int i = 0; i < frame->nb_samples; ++i)
                for (int c = 0; c < channels; ++c) {
                    const auto* const from = reinterpret_cast<const float*>(planar ? frame->extended_data[c] + i * 4 : frame->data[0] + (i * channels + c) * 4);
                    to.push_back(int16_t(std::clamp(std::lrint(*from * 32768.f), -32768l, 32767l)));
                }
            av_frame_unref(frame);
        }
    }
};

Decoder::Decoder() : codec_(std::make_unique<Codec>()) {}
Decoder::~Decoder() = default;

std::unique_ptr<Decoder> Decoder::open(int file, uint64_t offset, std::string& error) {
    av_log_set_level(AV_LOG_FATAL);
    std::unique_ptr<Decoder> d(new Decoder);
    Codec& c = *d->codec_;
    struct stat info{};
    uint32_t head[3] = {};                          // signature, bytes after the first eight, pictures
    if (fstat(file, &info) != 0 || pread(file, head, sizeof head, off_t(offset)) != ssize_t(sizeof head)) { error = "the film cannot be read"; return nullptr; }
    c.source.file = fcntl(file, F_DUPFD_CLOEXEC, 3);
    c.source.begin = int64_t(offset);
    c.source.size = std::min<int64_t>(int64_t(head[1]) + 8, info.st_size - c.source.begin);

    constexpr int kBuffer = 1 << 16;
    c.io = avio_alloc_context(static_cast<uint8_t*>(av_malloc(kBuffer)), kBuffer, 0, &c.source, &Source::read, nullptr, &Source::seek);
    c.input = avformat_alloc_context();
    c.input->pb = c.io;
    if (const int r = avformat_open_input(&c.input, nullptr, av_find_input_format("bink"), nullptr); r < 0) { error = av_error(r); return nullptr; }
    for (unsigned i = 0; i < c.input->nb_streams; ++i) {
        const auto type = c.input->streams[i]->codecpar->codec_type;
        if (type == AVMEDIA_TYPE_VIDEO && c.picture_stream < 0) c.picture_stream = int(i);
        if (type == AVMEDIA_TYPE_AUDIO && c.sound_stream < 0) c.sound_stream = int(i);
    }
    if (c.picture_stream < 0) { error = "the film has no pictures"; return nullptr; }
    if (!(c.picture = c.open_codec(c.picture_stream, error))) return nullptr;
    FilmFormat& f = d->format_;
    const AVStream& s = *c.input->streams[c.picture_stream];
    f.width = s.codecpar->width; f.height = s.codecpar->height;
    f.frames = int(head[2]);
    f.fps = av_q2d(s.avg_frame_rate);
    if (f.width <= 0 || f.height <= 0 || f.width > 4096 || f.height > 4096 || f.frames <= 0 || !(f.fps > 0.1 && f.fps < 240)) { error = "implausible film format"; return nullptr; }
    std::string why;
    if (c.sound_stream >= 0 && (c.sound = c.open_codec(c.sound_stream, why))) {
        f.sound_rate = c.sound->sample_rate;
        f.sound_channels = c.sound->ch_layout.nb_channels;
    } else if (c.sound_stream >= 0) log::warn(log::Cat::Audio, "a film stays silent: {}", why);
    return d;
}

bool Decoder::next() {
    Codec& c = *codec_;
    for (;;) {
        if (av_read_frame(c.input, c.packet) < 0) return false;
        const int stream = c.packet->stream_index;
        if (stream == c.sound_stream && c.sound) c.add_sound(sound_);
        else if (stream == c.picture_stream && avcodec_send_packet(c.picture, c.packet) == 0) {
            while (avcodec_receive_frame(c.picture, c.frame) == 0) { av_frame_unref(c.shown); av_frame_move_ref(c.shown, c.frame); }
        }
        av_packet_unref(c.packet);
        if (stream == c.picture_stream) return true;
    }
}
void Decoder::rewind() {
    Codec& c = *codec_;
    av_seek_frame(c.input, c.picture_stream, 0, AVSEEK_FLAG_BACKWARD);
    avcodec_flush_buffers(c.picture);
    if (c.sound) avcodec_flush_buffers(c.sound);
    sound_.clear();
}

void Decoder::copy(uint16_t* to, int row_pixels, bool six_bits_of_green, int scale) const {
    const AVFrame& f = *codec_->shown;
    const AVPixFmtDescriptor* const d = f.data[0] ? av_pix_fmt_desc_get(AVPixelFormat(f.format)) : nullptr;
    if (!d || d->nb_components < 3 || d->flags & AV_PIX_FMT_FLAG_RGB || d->comp[0].depth != 8) return;
    const int green_bits = six_bits_of_green ? 6 : 5;
    const auto level = [](int value, int bits) { return std::clamp(value, 0, 255) >> (8 - bits); };
    for (int y = 0; y < std::min(f.height, format_.height); ++y, to += row_pixels * scale) {
        const uint8_t* const light = f.data[0] + ptrdiff_t(y) * f.linesize[0];
        const uint8_t* const us = f.data[1] + ptrdiff_t(y >> d->log2_chroma_h) * f.linesize[1];
        const uint8_t* const vs = f.data[2] + ptrdiff_t(y >> d->log2_chroma_h) * f.linesize[2];
        for (int x = 0; x < std::min(f.width, format_.width); ++x) {
            const uint8_t u = us[x >> d->log2_chroma_w], v = vs[x >> d->log2_chroma_w];
            const int l = kColours.light[light[x]];
            const auto pixel = uint16_t(level(l + kColours.red_v[v], 5) << (green_bits + 5) | level(l + kColours.green_u[u] + kColours.green_v[v], green_bits) << 5 | level(l + kColours.blue_u[u], 5));
            std::fill_n(to + x * scale, scale, pixel);
        }
        for (int copy = 1; copy < scale; ++copy) std::copy_n(to, std::min(f.width, format_.width) * scale, to + row_pixels * copy);
    }
}
} // namespace pc2::video
