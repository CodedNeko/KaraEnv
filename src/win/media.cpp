// media.cpp — Media Foundation 디코딩
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "../i18n.h"
#include "media.h"

#include <windows.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <propvarutil.h>

#include <algorithm>
#include <chrono>

#include "../karaoke.h"
#include "miniaudio.h"

template <class T> static void SafeRelease(T*& p) { if (p) { p->Release(); p = nullptr; } }

// ---------------------------------------------------------------- 오디오
static bool mfDecode(const std::wstring& path, std::vector<float>& inter, uint32_t& rate, uint32_t& ch, std::string& err,
                     std::atomic<bool>* cancel) {
    IMFSourceReader* rd = nullptr; IMFMediaType* mt = nullptr; IMFMediaType* cur = nullptr;
    HRESULT hr = MFCreateSourceReaderFromURL(path.c_str(), nullptr, &rd);
    if (FAILED(hr)) { err = T("파일을 열 수 없음"); return false; }
    rd->SetStreamSelection((DWORD)MF_SOURCE_READER_ALL_STREAMS, FALSE);
    hr = rd->SetStreamSelection((DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM, TRUE);
    if (FAILED(hr)) { err = T("오디오 트랙이 없음"); SafeRelease(rd); return false; }
    MFCreateMediaType(&mt);
    mt->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
    mt->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_Float);
    hr = rd->SetCurrentMediaType((DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM, nullptr, mt);
    SafeRelease(mt);
    if (FAILED(hr)) { err = T("지원하지 않는 오디오 코덱"); SafeRelease(rd); return false; }
    rd->GetCurrentMediaType((DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM, &cur);
    UINT32 c = 0, r = 0;
    cur->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS, &c); cur->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, &r);
    SafeRelease(cur);
    if (!c || !r) { err = T("오디오 형식 정보 없음"); SafeRelease(rd); return false; }
    ch = c; rate = r;
    inter.clear();
    for (;;) {
        if (cancel && cancel->load()) { SafeRelease(rd); err = T("취소됨"); return false; }
        DWORD flags = 0; IMFSample* s = nullptr;
        hr = rd->ReadSample((DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM, 0, nullptr, &flags, nullptr, &s);
        if (FAILED(hr)) break;
        if (s) {
            IMFMediaBuffer* b = nullptr;
            if (SUCCEEDED(s->ConvertToContiguousBuffer(&b))) {
                BYTE* p = nullptr; DWORD len = 0;
                if (SUCCEEDED(b->Lock(&p, nullptr, &len))) {
                    const float* f = (const float*)p;
                    inter.insert(inter.end(), f, f + len / sizeof(float));
                    b->Unlock();
                }
                SafeRelease(b);
            }
            SafeRelease(s);
        }
        if (flags & MF_SOURCE_READERF_ENDOFSTREAM) break;
    }
    SafeRelease(rd);
    if (inter.empty()) { err = T("오디오를 읽지 못함"); return false; }
    return true;
}

bool decodeAudioFile(const std::wstring& path, uint32_t targetRate, std::vector<float>& stereo, uint64_t& frames,
                     std::string& err, std::atomic<bool>* cancel) {
    std::vector<float> inter; uint32_t rate = 0, ch = 0;
    if (mfDecode(path, inter, rate, ch, err, cancel)) {
        const uint64_t n = inter.size() / ch;
        std::vector<float> st(n * 2);
        for (uint64_t i = 0; i < n; ++i) {
            st[2 * i] = inter[i * ch];
            st[2 * i + 1] = ch > 1 ? inter[i * ch + 1] : inter[i * ch];
        }
        inter.clear(); inter.shrink_to_fit();
        stereo = kara::resampleStereo(st.data(), n, rate, targetRate, cancel);
        frames = stereo.size() / 2;
        return !(cancel && cancel->load());
    }
    // 대체: miniaudio (mp3/wav/flac)
    ma_decoder_config dc = ma_decoder_config_init(ma_format_f32, 2, targetRate);
    ma_decoder dec;
    if (ma_decoder_init_file_w(path.c_str(), &dc, &dec) != MA_SUCCESS) return false;  // err는 MF 쪽 메시지 유지
    stereo.clear();
    std::vector<float> chunk(8192 * 2);
    for (;;) {
        if (cancel && cancel->load()) break;
        ma_uint64 got = 0;
        ma_decoder_read_pcm_frames(&dec, chunk.data(), 8192, &got);
        if (!got) break;
        stereo.insert(stereo.end(), chunk.begin(), chunk.begin() + (size_t)got * 2);
    }
    ma_decoder_uninit(&dec);
    frames = stereo.size() / 2;
    err.clear();
    return frames > 0;
}
