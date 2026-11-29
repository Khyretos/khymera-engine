// Credit: see khy/voice/VoiceCodec.h.
#include "khy/voice/VoiceCodec.h"

#include <opus.h>

#include <algorithm>

namespace khy::voice {

namespace {
// opus_encoder_ctl(enc, OPUS_SET_X(value)) without the macro: OPUS_SET_X
// checks the value's type with C casts ((opus_int32)(x)), which
// -Wold-style-cast reports. An opus_int32 parameter checks the same.
void setOption(OpusEncoder* enc, int request, opus_int32 value) { opus_encoder_ctl(enc, request, value); }
} // namespace

VoiceEncoder::VoiceEncoder() {
    int err = OPUS_OK;
    m_enc = opus_encoder_create(kSampleRate, 1, OPUS_APPLICATION_VOIP, &err);
    if (err != OPUS_OK) {
        m_error = opus_strerror(err);
        m_enc = nullptr;
        return;
    }
    setOption(m_enc, OPUS_SET_BITRATE_REQUEST, 24000);
    setOption(m_enc, OPUS_SET_INBAND_FEC_REQUEST, 1);
    setOption(m_enc, OPUS_SET_PACKET_LOSS_PERC_REQUEST, 10);
    setOption(m_enc, OPUS_SET_SIGNAL_REQUEST, OPUS_SIGNAL_VOICE);
}

VoiceEncoder::~VoiceEncoder() {
    if (m_enc) opus_encoder_destroy(m_enc);
}

void VoiceEncoder::setBitrate(int bps) {
    if (m_enc) setOption(m_enc, OPUS_SET_BITRATE_REQUEST, std::clamp(bps, 6000, 96000));
}

void VoiceEncoder::setExpectedLoss(int percent) {
    if (m_enc) setOption(m_enc, OPUS_SET_PACKET_LOSS_PERC_REQUEST, std::clamp(percent, 0, 100));
}

std::vector<uint8_t> VoiceEncoder::encode(const float* frame) {
    if (!m_enc) return {};
    uint8_t buf[512];
    const opus_int32 n = opus_encode_float(m_enc, frame, kFrameSamples, buf, 256); // kMaxVoiceBytes
    if (n <= 0) return {};
    return { buf, buf + n };
}

VoiceDecoder::VoiceDecoder() {
    int err = OPUS_OK;
    m_dec = opus_decoder_create(kSampleRate, 1, &err);
    if (err != OPUS_OK) m_dec = nullptr;
}

VoiceDecoder::~VoiceDecoder() {
    if (m_dec) opus_decoder_destroy(m_dec);
}

bool VoiceDecoder::decode(const std::vector<uint8_t>& frame, float* out) {
    const int n = m_dec && !frame.empty() ? opus_decode_float(m_dec, frame.data(), static_cast<opus_int32>(frame.size()), out, kFrameSamples, 0) : -1;
    if (n == kFrameSamples) return true;
    std::fill(out, out + kFrameSamples, 0.0f);
    return false;
}

bool VoiceDecoder::conceal(const std::vector<uint8_t>* next, float* out) {
    int n = -1;
    if (m_dec && next && !next->empty()) n = opus_decode_float(m_dec, next->data(), static_cast<opus_int32>(next->size()), out, kFrameSamples, 1);
    if (n != kFrameSamples && m_dec) n = opus_decode_float(m_dec, nullptr, 0, out, kFrameSamples, 0);
    if (n == kFrameSamples) return true;
    std::fill(out, out + kFrameSamples, 0.0f);
    return false;
}

} // namespace khy::voice
