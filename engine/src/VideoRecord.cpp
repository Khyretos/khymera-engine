// Recording AV1 WebM (khy/Video.h Recorder): RGBA pictures made into YUV 4:2:0 (BT.709, limited range), encoded by
// SVT-AV1 on a thread of its own, the sound by Opus, and both written by libwebm's mkvmuxer when the recording ends.

#include "khy/Branding.h"
#include "khy/Video.h"

#include <cmath>
#include <algorithm>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <mutex>
#include <system_error>
#include <thread>

#if KHY_HAVE_VIDEO_RECORDING
#include <EbSvtAv1Enc.h>
#include <mkvmuxer/mkvmuxer.h>
#include <mkvmuxer/mkvwriter.h>
#include <opus.h>
#endif

namespace khy::video {

Recorder::~Recorder() = default;

#if KHY_HAVE_VIDEO_RECORDING

bool recordingAvailable() { return true; }

namespace {

// opus_encoder_ctl(enc, OPUS_SET_X(value)) without the macro (its C casts trip -Wold-style-cast).
void setOpus(OpusEncoder* enc, int request, opus_int32 value) { opus_encoder_ctl(enc, request, value); }
int opusLookahead(OpusEncoder* enc) {
    opus_int32 v = 0;
    opus_encoder_ctl(enc, OPUS_GET_LOOKAHEAD_REQUEST, &v);
    return static_cast<int>(v);
}

// One encoded picture: its bytes (temporal delimiter taken off, as WebM wants), when it shows, and whether a player
// can start from it.
struct Packet {
    std::vector<uint8_t> bytes;
    long long ns = 0;
    bool key = false;
};

// Reads `n` bits from an AV1 sequence header (for the av1C box: profile, level, tier, bit depth).
struct Bits {
    const uint8_t* p;
    size_t size, at = 0;
    unsigned read(int n) {
        unsigned v = 0;
        for (int i = 0; i < n; ++i, ++at) v = (v << 1) | (at / 8 < size ? (p[at / 8] >> (7 - at % 8)) & 1u : 0u);
        return v;
    }
};

// The av1C CodecPrivate WebM players want (AV1-ISOBMFF 2.3): four bytes from the sequence header, then the sequence
// header OBU itself. `obus` is what svt_av1_enc_stream_header gives.
std::vector<uint8_t> av1Config(const uint8_t* obus, size_t size) {
    unsigned profile = 0, level = 31, tier = 0;
    // The sequence header OBU: type 1. Its header byte, optional extension byte, then a leb128 size.
    size_t at = 0;
    while (at < size) {
        const uint8_t h = obus[at];
        const unsigned type = (h >> 3) & 15u;
        size_t i = at + 1 + ((h & 4u) ? 1 : 0);
        size_t len = 0;
        for (int s = 0; i < size; ++s) {
            const uint8_t b = obus[i++];
            len |= static_cast<size_t>(b & 0x7f) << (7 * s);
            if (!(b & 0x80)) break;
        }
        if (type == 1 && i + len <= size) {
            Bits b{ obus + i, len };
            profile = b.read(3);
            b.read(1);                         // still_picture
            const unsigned reduced = b.read(1); // reduced_still_picture_header
            if (reduced) {
                level = b.read(5);
            } else if (!b.read(1)) {            // no timing_info (SVT's default): the operating points come next
                const unsigned delays = b.read(1);
                (void)b.read(5);                // operating_points_cnt_minus_1: the first point is the one
                b.read(12);
                level = b.read(5);
                if (level > 7) tier = b.read(1);
                (void)delays;
            }
            std::vector<uint8_t> c = { 0x81, static_cast<uint8_t>((profile << 5) | level),
                                       static_cast<uint8_t>(tier << 7), 0x00 }; // 8-bit 4:2:0, chroma position 0
            if (profile == 0) c[2] |= 0x0C;    // subsampling_x, subsampling_y
            c.insert(c.end(), obus + at, obus + i + len);
            return c;
        }
        at = i + len;
    }
    return { 0x81, 0x1F, 0x0C, 0x00 };
}

class SvtRecorder final : public Recorder {
public:
    ~SvtRecorder() override {
        stopThread();
        if (m_svt) {
            svt_av1_enc_deinit(m_svt);
            svt_av1_enc_deinit_handle(m_svt);
        }
    }

    bool open(const std::filesystem::path& file, int w, int h, const RecordOptions& o, std::string* error) {
        m_file = file;
        m_width = w & ~1;
        m_height = h & ~1;
        m_fps = std::clamp(o.fps, 1, 240);
        if (m_width < 64 || m_height < 64) return fail(error, "a recording is at least 64 x 64 pixels");
        EbSvtAv1EncConfiguration cfg{};
        if (svt_av1_enc_init_handle(&m_svt, &cfg) != EB_ErrorNone || !m_svt) return fail(error, "the AV1 encoder could not start");
        cfg.source_width = static_cast<uint32_t>(m_width);
        cfg.source_height = static_cast<uint32_t>(m_height);
        cfg.frame_rate_numerator = static_cast<uint32_t>(m_fps);
        cfg.frame_rate_denominator = 1;
        cfg.encoder_bit_depth = 8;
        const std::string crf = std::to_string(std::clamp(o.quality, 0, 63)), preset = std::to_string(std::clamp(o.speed, 0, 13));
        const std::string keyint = std::to_string(m_fps * 5); // a key picture every 5 seconds: seeking stays quick
        svt_av1_enc_parse_parameter(&cfg, "crf", crf.c_str());
        svt_av1_enc_parse_parameter(&cfg, "preset", preset.c_str());
        svt_av1_enc_parse_parameter(&cfg, "keyint", keyint.c_str());
        cfg.color_primaries = EB_CICP_CP_BT_709;
        cfg.transfer_characteristics = EB_CICP_TC_BT_709;
        cfg.matrix_coefficients = EB_CICP_MC_BT_709;
        cfg.color_range = EB_CR_STUDIO_RANGE;
        if (svt_av1_enc_set_parameter(m_svt, &cfg) != EB_ErrorNone) return fail(error, "the AV1 encoder refused these settings");
        if (svt_av1_enc_init(m_svt) != EB_ErrorNone) return fail(error, "the AV1 encoder could not start");
        EbBufferHeaderType* header = nullptr;
        if (svt_av1_enc_stream_header(m_svt, &header) == EB_ErrorNone && header) {
            m_codecPrivate = av1Config(header->p_buffer, header->n_filled_len);
            svt_av1_enc_stream_header_release(header);
        }
        // The file is opened now, so a folder that can't be written says so at the start, not after the recording.
        std::error_code ec;
        if (file.has_parent_path()) std::filesystem::create_directories(file.parent_path(), ec);
        if (!m_writer.Open(file.string().c_str())) return fail(error, "can't write " + file.string());
        m_thread = std::thread([this] { work(); });
        return true;
    }

    bool add(const uint8_t* rgba, int w, int h, double seconds) override {
        if (!rgba || w < m_width || h < m_height) {
            m_error = "the picture is smaller than the recording";
            return false;
        }
        Frame f;
        f.width = m_width;
        f.height = m_height;
        f.seconds = seconds;
        f.rgba.resize(static_cast<size_t>(m_width) * static_cast<size_t>(m_height) * 4u);
        for (int y = 0; y < m_height; ++y)
            std::memcpy(f.rgba.data() + static_cast<size_t>(y) * static_cast<size_t>(m_width) * 4u,
                        rgba + static_cast<size_t>(y) * static_cast<size_t>(w) * 4u, static_cast<size_t>(m_width) * 4u);
        std::unique_lock<std::mutex> lock(m_mutex);
        m_space.wait(lock, [this] { return m_queue.size() < 6 || m_failed; }); // at most 6 behind: the game waits, nothing is dropped
        if (m_failed) {
            m_error = m_workError;
            return false;
        }
        m_queue.push_back(std::move(f));
        ++m_frames;
        m_ready.notify_one();
        return true;
    }

    void setSound(std::vector<float> stereo48k) override { m_sound = std::move(stereo48k); }
    int frames() const override { return m_frames; }

    bool finish(std::string* error) override {
        stopThread();
        if (m_failed) return fail(error, m_workError);
        if (m_packets.empty()) return fail(error, "nothing was recorded");
        mkvmuxer::Segment seg;
        if (!seg.Init(&m_writer)) return fail(error, "can't write " + m_file.string());
        seg.set_mode(mkvmuxer::Segment::kFile);
        seg.OutputCues(true);
        seg.GetSegmentInfo()->set_writing_app(branding::kEngineName);
        const uint64_t vt = seg.AddVideoTrack(m_width, m_height, 0);
        auto* video = static_cast<mkvmuxer::VideoTrack*>(seg.GetTrackByNumber(vt));
        if (!video) return fail(error, "can't write " + m_file.string());
        video->set_codec_id("V_AV1");
        video->set_frame_rate(static_cast<double>(m_fps));
        if (!m_codecPrivate.empty()) video->SetCodecPrivate(m_codecPrivate.data(), m_codecPrivate.size());
        seg.CuesTrack(vt);

        // The sound, as 20 ms Opus packets.
        std::vector<Packet> sound;
        uint64_t at = 0;
        if (m_sound.size() >= 1920) {
            int err = 0;
            OpusEncoder* enc = opus_encoder_create(48000, 2, OPUS_APPLICATION_AUDIO, &err);
            if (enc && err == OPUS_OK) {
                setOpus(enc, OPUS_SET_BITRATE_REQUEST, 160000);
                const int preSkip = opusLookahead(enc);
                const uint64_t audio = seg.AddAudioTrack(48000, 2, 0);
                auto* track = static_cast<mkvmuxer::AudioTrack*>(seg.GetTrackByNumber(audio));
                if (track) {
                    track->set_codec_id("A_OPUS");
                    const uint8_t head[19] = { 'O', 'p', 'u', 's', 'H', 'e', 'a', 'd', 1, 2, static_cast<uint8_t>(preSkip & 0xff),
                                               static_cast<uint8_t>(preSkip >> 8), 0x80, 0xBB, 0, 0, 0, 0, 0 }; // 48000 Hz, gain 0, mapping 0
                    track->SetCodecPrivate(head, sizeof head);
                    track->set_codec_delay(static_cast<uint64_t>(preSkip) * 1000000000ull / 48000ull);
                    track->set_seek_pre_roll(80000000ull);
                    std::vector<float> block(1920, 0.0f);
                    uint8_t out[4000];
                    const size_t frames = m_sound.size() / 2 + static_cast<size_t>(preSkip); // its lookahead flushed too
                    for (size_t f = 0; f < frames; f += 960) {
                        for (size_t i = 0; i < 1920; ++i) {
                            const size_t s = f * 2 + i;
                            block[i] = s < m_sound.size() ? m_sound[s] : 0.0f;
                        }
                        const int n = opus_encode_float(enc, block.data(), 960, out, sizeof out);
                        if (n <= 0) break;
                        sound.push_back({ std::vector<uint8_t>(out, out + n), static_cast<long long>(f * 1000000000ull / 48000ull), true });
                    }
                    at = audio;
                }
            }
            if (enc) opus_encoder_destroy(enc);
        }
        // Both tracks in time order (mkvmuxer wants it so).
        size_t v = 0, a = 0;
        while (v < m_packets.size() || a < sound.size()) {
            const bool takeVideo = a >= sound.size() || (v < m_packets.size() && m_packets[v].ns <= sound[a].ns);
            const Packet& p = takeVideo ? m_packets[v++] : sound[a++];
            if (!seg.AddFrame(p.bytes.data(), p.bytes.size(), takeVideo ? vt : at, static_cast<uint64_t>(std::max(0ll, p.ns)), p.key))
                return fail(error, "can't write " + m_file.string());
        }
        if (!seg.Finalize()) return fail(error, "can't finish " + m_file.string());
        m_writer.Close();
        return true;
    }

private:
    void stopThread() {
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_stop = true;
        }
        m_ready.notify_all();
        if (m_thread.joinable()) m_thread.join();
    }

    // The encoding thread: pictures from the queue to SVT-AV1, its packets kept for finish().
    void work() {
        std::vector<uint8_t> yuv(static_cast<size_t>(m_width) * static_cast<size_t>(m_height) * 3u / 2u);
        for (;;) {
            Frame f;
            {
                std::unique_lock<std::mutex> lock(m_mutex);
                m_ready.wait(lock, [this] { return !m_queue.empty() || m_stop; });
                if (m_queue.empty()) break; // stopped, all sent
                f = std::move(m_queue.front());
                m_queue.pop_front();
            }
            m_space.notify_one();
            toYuv(f, yuv);
            EbSvtIOFormat io{};
            io.luma = yuv.data();
            io.cb = yuv.data() + static_cast<size_t>(m_width) * static_cast<size_t>(m_height);
            io.cr = io.cb + static_cast<size_t>(m_width / 2) * static_cast<size_t>(m_height / 2);
            io.y_stride = static_cast<uint32_t>(m_width);
            io.cb_stride = io.cr_stride = static_cast<uint32_t>(m_width / 2);
            EbBufferHeaderType in{};
            in.size = sizeof in;
            in.p_buffer = reinterpret_cast<uint8_t*>(&io);
            in.n_filled_len = static_cast<uint32_t>(yuv.size());
            in.pts = static_cast<int64_t>(m_times.size());
            in.pic_type = EB_AV1_INVALID_PICTURE;
            m_times.push_back(static_cast<long long>(f.seconds * 1e9));
            if (svt_av1_enc_send_picture(m_svt, &in) != EB_ErrorNone && !failWork("the AV1 encoder failed")) return;
            if (!drain(false)) return;
        }
        EbBufferHeaderType eos{};
        eos.size = sizeof eos;
        eos.flags = EB_BUFFERFLAG_EOS;
        svt_av1_enc_send_picture(m_svt, &eos);
        drain(true);
    }

    // Takes the packets SVT-AV1 has ready (all of them at the end). False when it failed.
    bool drain(bool last) {
        for (;;) {
            EbBufferHeaderType* out = nullptr;
            const EbErrorType r = svt_av1_enc_get_packet(m_svt, &out, last ? 1 : 0);
            if (r == EB_NoErrorEmptyQueue) return true;
            if (r != EB_ErrorNone || !out) return failWork("the AV1 encoder failed");
            const bool eos = (out->flags & EB_BUFFERFLAG_EOS) != 0;
            if (out->n_filled_len > 0) {
                const uint8_t* p = out->p_buffer;
                size_t n = out->n_filled_len;
                if (n >= 2 && p[0] == 0x12 && p[1] == 0x00) { // the temporal delimiter: WebM leaves it out
                    p += 2;
                    n -= 2;
                }
                const size_t i = static_cast<size_t>(std::max<int64_t>(0, out->pts));
                Packet pk{ std::vector<uint8_t>(p, p + n), i < m_times.size() ? m_times[i] : 0, out->pic_type == EB_AV1_KEY_PICTURE };
                // A player needs the times in order: a packet's time is never before the last one's.
                if (!m_packets.empty() && pk.ns <= m_packets.back().ns) pk.ns = m_packets.back().ns + 1;
                m_packets.push_back(std::move(pk));
            }
            svt_av1_enc_release_out_buffer(&out);
            if (eos) return true;
        }
    }

    // RGBA to 8-bit YUV 4:2:0, BT.709 limited range (what the file says it is); chroma from each 2x2 block.
    void toYuv(const Frame& f, std::vector<uint8_t>& yuv) const {
        const int w = m_width, h = m_height;
        uint8_t* Y = yuv.data();
        uint8_t* U = Y + static_cast<size_t>(w) * static_cast<size_t>(h);
        uint8_t* V = U + static_cast<size_t>(w / 2) * static_cast<size_t>(h / 2);
        auto px = [&](int x, int y) { return f.rgba.data() + (static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 4u; };
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const uint8_t* p = px(x, y);
                const float l = 0.2126f * float(p[0]) + 0.7152f * float(p[1]) + 0.0722f * float(p[2]);
                Y[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)] = static_cast<uint8_t>(std::lround(16.0f + l * (219.0f / 255.0f)));
            }
        for (int y = 0; y < h / 2; ++y)
            for (int x = 0; x < w / 2; ++x) {
                float r = 0, g = 0, b = 0;
                for (int dy = 0; dy < 2; ++dy)
                    for (int dx = 0; dx < 2; ++dx) {
                        const uint8_t* p = px(x * 2 + dx, y * 2 + dy);
                        r += float(p[0]);
                        g += float(p[1]);
                        b += float(p[2]);
                    }
                r *= 0.25f;
                g *= 0.25f;
                b *= 0.25f;
                const float l = 0.2126f * r + 0.7152f * g + 0.0722f * b;
                const float cb = (b - l) / 1.8556f, cr = (r - l) / 1.5748f;
                const size_t i = static_cast<size_t>(y) * static_cast<size_t>(w / 2) + static_cast<size_t>(x);
                U[i] = static_cast<uint8_t>(std::clamp(128.0f + cb * (224.0f / 255.0f) + 0.5f, 0.0f, 255.0f));
                V[i] = static_cast<uint8_t>(std::clamp(128.0f + cr * (224.0f / 255.0f) + 0.5f, 0.0f, 255.0f));
            }
    }

    bool failWork(const std::string& e) {
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_failed = true;
            m_workError = e;
        }
        m_space.notify_all();
        return false;
    }
    bool fail(std::string* error, const std::string& e) {
        m_error = e;
        if (error) *error = e;
        return false;
    }

    std::filesystem::path m_file;
    int m_fps = 30;
    EbComponentType* m_svt = nullptr;
    mkvmuxer::MkvWriter m_writer;
    std::vector<uint8_t> m_codecPrivate;
    std::thread m_thread;
    std::mutex m_mutex;
    std::condition_variable m_ready, m_space;
    std::deque<Frame> m_queue;
    bool m_stop = false, m_failed = false;
    std::string m_workError;
    int m_frames = 0;
    std::vector<long long> m_times; // each sent picture's time, by its number (the encoder's pts)
    std::vector<Packet> m_packets;
    std::vector<float> m_sound;
};

} // namespace

std::unique_ptr<Recorder> Recorder::start(const std::filesystem::path& file, int width, int height, const RecordOptions& options, std::string* error) {
    auto r = std::make_unique<SvtRecorder>();
    if (!r->open(file, width, height, options, error)) return nullptr;
    return r;
}

#else // no recording in this build

bool recordingAvailable() { return false; }

std::unique_ptr<Recorder> Recorder::start(const std::filesystem::path&, int, int, const RecordOptions&, std::string* error) {
    if (error) *error = "this build records no video (KHY_ENABLE_VIDEO_RECORDING is off: phones and the web don't record)";
    return nullptr;
}

#endif

} // namespace khy::video
