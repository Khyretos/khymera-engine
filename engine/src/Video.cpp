// AV1 WebM video (khy/Video.h): libwebm's mkvparser finds the frames, dav1d decodes them, and the YUV pictures are
// made RGBA here. The sound track is Opus, decoded with libopus.

#include "khy/Video.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>

#if KHY_HAVE_VIDEO
#include <dav1d/dav1d.h>
#include <mkvparser/mkvparser.h>
#endif
#if KHY_HAVE_VIDEO && KHY_HAVE_OPUSFILE
#include <opus.h>
#endif

namespace khy::video {

Player::~Player() = default;

#if KHY_HAVE_VIDEO

bool available() { return true; }

namespace {

// mkvparser reads through this, and the frames are read from it: the file's bytes in memory, or the file itself
// (a long cutscene is never read in whole; only the frame being decoded is).
class Source final : public mkvparser::IMkvReader {
public:
    explicit Source(std::vector<uint8_t> b) : m_bytes(std::move(b)), m_size(static_cast<long long>(m_bytes.size())) {}
    explicit Source(const std::filesystem::path& file) : m_file(file, std::ios::binary) {
        if (!m_file) return;
        m_file.seekg(0, std::ios::end);
        m_size = static_cast<long long>(m_file.tellg());
        m_file.seekg(0);
        m_streamed = true;
    }
    bool ok() const { return m_streamed || !m_bytes.empty(); }
    int Read(long long pos, long len, unsigned char* buf) override {
        if (pos < 0 || len < 0 || pos + len > m_size) return -1;
        if (len == 0) return 0;
        if (!m_streamed) {
            std::memcpy(buf, m_bytes.data() + pos, static_cast<size_t>(len));
            return 0;
        }
        m_file.clear();
        m_file.seekg(pos);
        m_file.read(reinterpret_cast<char*>(buf), len);
        return m_file.gcount() == len ? 0 : -1;
    }
    int Length(long long* total, long long* available) override {
        if (total) *total = m_size;
        if (available) *available = m_size;
        return 0;
    }

private:
    std::vector<uint8_t> m_bytes;
    std::ifstream m_file;
    long long m_size = 0;
    bool m_streamed = false;
};

// One frame of one track: where its bytes are in the file and when it shows.
struct Packet {
    long long pos = 0;
    long len = 0;
    long long ns = 0;
    bool key = false;
};

uint8_t clamp8(float v) { return static_cast<uint8_t>(std::lround(std::clamp(v, 0.0f, 255.0f))); }

// The YUV picture as RGBA, by the colour matrix and range the video says (BT.709 when it says nothing).
template <typename T>
void toRgba(const Dav1dPicture& pic, std::vector<uint8_t>& out) {
    const int w = pic.p.w, h = pic.p.h;
    const int bpc = pic.p.bpc;
    const float maxv = static_cast<float>((1 << bpc) - 1);
    const float scale = static_cast<float>(1 << (bpc - 8));
    const bool full = pic.seq_hdr && pic.seq_hdr->color_range;
    const bool mono = pic.p.layout == DAV1D_PIXEL_LAYOUT_I400;
    const int ssx = pic.p.layout == DAV1D_PIXEL_LAYOUT_I444 ? 0 : 1;
    const int ssy = pic.p.layout == DAV1D_PIXEL_LAYOUT_I420 ? 1 : 0;
    float kr = 0.2126f, kb = 0.0722f; // BT.709
    if (pic.seq_hdr) {
        switch (pic.seq_hdr->mtrx) {
        case DAV1D_MC_BT470BG:
        case DAV1D_MC_BT601: kr = 0.299f; kb = 0.114f; break;
        case DAV1D_MC_BT2020_NCL:
        case DAV1D_MC_BT2020_CL: kr = 0.2627f; kb = 0.0593f; break;
        default: break;
        }
    }
    const float kg = 1.0f - kr - kb;
    const float crR = 2.0f * (1.0f - kr), cbB = 2.0f * (1.0f - kb);
    const float cbG = -cbB * kb / kg, crG = -crR * kr / kg;
    const float yOff = full ? 0.0f : 16.0f * scale, yMul = full ? 255.0f / maxv : 255.0f / (219.0f * scale);
    const float cMul = full ? 255.0f / maxv : 255.0f / (224.0f * scale);
    const float cMid = 128.0f * scale;
    out.resize(static_cast<size_t>(w) * static_cast<size_t>(h) * 4u);
    const auto* yp = static_cast<const uint8_t*>(pic.data[0]);
    const auto* up = static_cast<const uint8_t*>(pic.data[1]);
    const auto* vp = static_cast<const uint8_t*>(pic.data[2]);
    for (int y = 0; y < h; ++y) {
        const T* yr = reinterpret_cast<const T*>(yp + static_cast<ptrdiff_t>(y) * pic.stride[0]);
        const T* ur = mono ? nullptr : reinterpret_cast<const T*>(up + static_cast<ptrdiff_t>(y >> ssy) * pic.stride[1]);
        const T* vr = mono ? nullptr : reinterpret_cast<const T*>(vp + static_cast<ptrdiff_t>(y >> ssy) * pic.stride[1]);
        uint8_t* o = out.data() + static_cast<size_t>(y) * static_cast<size_t>(w) * 4u;
        for (int x = 0; x < w; ++x) {
            const float Y = (static_cast<float>(yr[x]) - yOff) * yMul;
            float r = Y, g = Y, b = Y;
            if (!mono) {
                const float U = (static_cast<float>(ur[x >> ssx]) - cMid) * cMul;
                const float V = (static_cast<float>(vr[x >> ssx]) - cMid) * cMul;
                r = Y + crR * V;
                g = Y + cbG * U + crG * V;
                b = Y + cbB * U;
            }
            o[0] = clamp8(r);
            o[1] = clamp8(g);
            o[2] = clamp8(b);
            o[3] = 255;
            o += 4;
        }
    }
}

class WebmPlayer final : public Player {
public:
    ~WebmPlayer() override {
        dav1d_data_unref(&m_data);
        if (m_dav1d) dav1d_close(&m_dav1d);
    }

    bool load(std::unique_ptr<Source> source, std::string* error) {
        m_reader = std::move(source);
        long long pos = 0;
        mkvparser::EBMLHeader header;
        if (header.Parse(m_reader.get(), pos) < 0) return fail(error, "not a WebM file");
        mkvparser::Segment* seg = nullptr;
        if (mkvparser::Segment::CreateInstance(m_reader.get(), pos, seg) != 0 || !seg)
            return fail(error, "the WebM file has no segment");
        m_segment.reset(seg);
        if (m_segment->Load() < 0) return fail(error, "the WebM file is cut short or damaged");

        const mkvparser::Tracks* tracks = m_segment->GetTracks();
        long videoTrack = -1, soundTrack = -1;
        std::string otherVideo;
        for (unsigned long i = 0; tracks && i < tracks->GetTracksCount(); ++i) {
            const mkvparser::Track* t = tracks->GetTrackByIndex(i);
            if (!t) continue;
            const std::string codec = t->GetCodecId() ? t->GetCodecId() : "";
            if (t->GetType() == mkvparser::Track::kVideo) {
                if (codec == "V_AV1" && videoTrack < 0) {
                    videoTrack = t->GetNumber();
                    const auto* vt = static_cast<const mkvparser::VideoTrack*>(t);
                    m_info.width = static_cast<int>(vt->GetWidth());
                    m_info.height = static_cast<int>(vt->GetHeight());
                    m_info.fps = vt->GetFrameRate();
                } else if (otherVideo.empty()) {
                    otherVideo = codec;
                }
            } else if (t->GetType() == mkvparser::Track::kAudio && codec == "A_OPUS" && soundTrack < 0) {
                soundTrack = t->GetNumber();
                size_t n = 0;
                const unsigned char* head = t->GetCodecPrivate(n);
                if (head && n >= 19) m_opusHead.assign(head, head + n);
                m_info.soundChannels = static_cast<int>(static_cast<const mkvparser::AudioTrack*>(t)->GetChannels());
            }
        }
        if (videoTrack < 0)
            return fail(error, otherVideo.empty() ? "the file has no video"
                                                  : "the video is " + otherVideo + ", not AV1: import it in the editor to make it AV1");

        for (const mkvparser::Cluster* c = m_segment->GetFirst(); c && !c->EOS(); c = m_segment->GetNext(c)) {
            const mkvparser::BlockEntry* be = nullptr;
            if (c->GetFirst(be) < 0) break;
            while (be && !be->EOS()) {
                const mkvparser::Block* b = be->GetBlock();
                const long track = static_cast<long>(b->GetTrackNumber());
                if (track == videoTrack || track == soundTrack) {
                    for (int f = 0; f < b->GetFrameCount(); ++f) {
                        const mkvparser::Block::Frame& fr = b->GetFrame(f);
                        Packet p{fr.pos, fr.len, b->GetTime(c), b->IsKey()};
                        (track == videoTrack ? m_video : m_sound).push_back(p);
                    }
                }
                if (c->GetNext(be, be) < 0) break;
            }
        }
        if (m_video.empty()) return fail(error, "the video has no frames");
        // Frames are stored in decoding order; AV1 shows them in that order too (hidden frames are not stored apart).
        m_info.frames = static_cast<int>(m_video.size());
        if (const mkvparser::SegmentInfo* si = m_segment->GetInfo(); si && si->GetDuration() > 0)
            m_info.seconds = static_cast<double>(si->GetDuration()) * 1e-9;
        if (m_info.fps <= 0.0 && m_video.size() > 1) {
            const double span = static_cast<double>(m_video.back().ns - m_video.front().ns) * 1e-9;
            if (span > 0.0) m_info.fps = static_cast<double>(m_video.size() - 1) / span;
        }
        if (m_info.seconds <= 0.0 && m_info.fps > 0.0)
            m_info.seconds = static_cast<double>(m_video.back().ns) * 1e-9 + 1.0 / m_info.fps;
#if KHY_HAVE_OPUSFILE
        m_info.hasSound = soundTrack >= 0 && !m_sound.empty() && m_opusHead.size() >= 19 &&
                          m_opusHead[18] == 0 && (m_info.soundChannels == 1 || m_info.soundChannels == 2);
#endif
        if (!m_info.hasSound) m_info.soundChannels = 0;
        if (!startDecoder()) return fail(error, m_error);
        return true;
    }

    bool next(Frame& out) override {
        for (;;) {
            if (!m_data.sz && m_next < m_video.size()) {
                const Packet& p = m_video[m_next++];
                uint8_t* dst = dav1d_data_create(&m_data, static_cast<size_t>(p.len));
                if (!dst) return setError("out of memory");
                if (m_reader->Read(p.pos, p.len, dst) != 0) {
                    dav1d_data_unref(&m_data);
                    return setError("the video file could not be read");
                }
                m_data.m.timestamp = p.ns;
            }
            if (m_data.sz) {
                const int r = dav1d_send_data(m_dav1d, &m_data);
                if (r < 0 && r != DAV1D_ERR(EAGAIN)) {
                    dav1d_data_unref(&m_data);
                    return setError("a video frame could not be decoded");
                }
            }
            Dav1dPicture pic{};
            const int r = dav1d_get_picture(m_dav1d, &pic);
            if (r == 0) {
                const long long ns = pic.m.timestamp;
                if (ns < m_skipBeforeNs) {
                    dav1d_picture_unref(&pic);
                    continue;
                }
                out.width = pic.p.w;
                out.height = pic.p.h;
                out.seconds = static_cast<double>(ns) * 1e-9;
                if (pic.p.bpc > 8) toRgba<uint16_t>(pic, out.rgba);
                else toRgba<uint8_t>(pic, out.rgba);
                m_info.bitDepth = pic.p.bpc;
                dav1d_picture_unref(&pic);
                return true;
            }
            if (r != DAV1D_ERR(EAGAIN)) return setError("a video frame could not be decoded");
            if (!m_data.sz && m_next >= m_video.size()) return false; // all shown
        }
    }

    bool seek(double seconds) override {
        const long long ns = static_cast<long long>(std::max(0.0, seconds) * 1e9);
        size_t at = 0;
        for (size_t i = 0; i < m_video.size(); ++i) {
            if (m_video[i].ns > ns) break;
            if (m_video[i].key) at = i;
        }
        dav1d_data_unref(&m_data);
        dav1d_flush(m_dav1d);
        m_next = at;
        // the picture showing at `seconds` is the last one starting at or before it
        m_skipBeforeNs = 0;
        for (size_t i = at; i < m_video.size() && m_video[i].ns <= ns; ++i) m_skipBeforeNs = m_video[i].ns;
        return true;
    }

    std::vector<float> sound() override {
        std::vector<float> pcm;
#if KHY_HAVE_OPUSFILE
        if (!m_info.hasSound) return pcm;
        const int ch = m_info.soundChannels;
        int err = 0;
        OpusDecoder* dec = opus_decoder_create(48000, ch, &err);
        if (!dec || err != OPUS_OK) return pcm;
        const int preSkip = m_opusHead[10] | (m_opusHead[11] << 8);
        std::vector<float> buf(5760u * static_cast<size_t>(ch)); // 120 ms, the longest Opus packet
        std::vector<unsigned char> packet;
        for (const Packet& p : m_sound) {
            packet.resize(static_cast<size_t>(p.len));
            if (m_reader->Read(p.pos, p.len, packet.data()) != 0) break;
            const int n = opus_decode_float(dec, packet.data(), static_cast<opus_int32>(p.len), buf.data(), 5760, 0);
            if (n > 0) pcm.insert(pcm.end(), buf.begin(), buf.begin() + n * ch);
        }
        opus_decoder_destroy(dec);
        const size_t skip = std::min(pcm.size(), static_cast<size_t>(preSkip) * static_cast<size_t>(ch));
        pcm.erase(pcm.begin(), pcm.begin() + static_cast<ptrdiff_t>(skip));
#endif
        return pcm;
    }

private:
    struct SegmentDeleter {
        void operator()(mkvparser::Segment* s) const { delete s; }
    };

    bool startDecoder() {
        Dav1dSettings s;
        dav1d_default_settings(&s);
        s.n_threads = 0;          // as many as the computer has
        s.max_frame_delay = 1;    // a picture for each frame sent: no lag when a video starts or seeks
        s.logger.callback = nullptr;
        if (dav1d_open(&m_dav1d, &s) < 0) return setError("the AV1 decoder could not start");
        return true;
    }
    bool setError(const std::string& e) {
        m_error = e;
        return false;
    }
    bool fail(std::string* error, const std::string& e) {
        m_error = e;
        if (error) *error = e;
        return false;
    }

    std::unique_ptr<Source> m_reader;
    std::unique_ptr<mkvparser::Segment, SegmentDeleter> m_segment; // after m_reader: freed before it
    std::vector<Packet> m_video, m_sound;
    std::vector<uint8_t> m_opusHead;
    Dav1dContext* m_dav1d = nullptr;
    Dav1dData m_data{};
    size_t m_next = 0;
    long long m_skipBeforeNs = 0;
};

} // namespace

std::unique_ptr<Player> Player::openMemory(std::vector<uint8_t> bytes, std::string* error) {
    auto p = std::make_unique<WebmPlayer>();
    if (!p->load(std::make_unique<Source>(std::move(bytes)), error)) return nullptr;
    return p;
}

std::unique_ptr<Player> Player::open(const std::filesystem::path& file, std::string* error) {
    auto source = std::make_unique<Source>(file);
    if (!source->ok()) {
        if (error) *error = "can't open " + file.string();
        return nullptr;
    }
    auto p = std::make_unique<WebmPlayer>();
    if (!p->load(std::move(source), error)) return nullptr;
    return p;
}

#else // no video in this build

bool available() { return false; }

std::unique_ptr<Player> Player::openMemory(std::vector<uint8_t>, std::string* error) {
    if (error) *error = "this build plays no video (KHY_ENABLE_VIDEO is off)";
    return nullptr;
}

std::unique_ptr<Player> Player::open(const std::filesystem::path& file, std::string* error) {
    if (error) *error = "this build plays no video (KHY_ENABLE_VIDEO is off): can't open " + file.string();
    return nullptr;
}

#endif

} // namespace khy::video
