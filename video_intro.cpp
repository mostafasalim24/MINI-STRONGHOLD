// Cinematic startup video for Kings of Mesopotamia.
//
// Uses the Media Foundation source reader that ships with Windows to decode the
// original MP4 (H.264 video + AAC audio).  No external player, codec pack or
// transcoded copy is needed.  Video is uploaded to a raylib texture and drawn
// with aspect-fit letterboxing; audio is decoded to PCM and streamed through a
// raylib AudioStream so it stays synchronised with the picture.
#include "video_intro.h"
#include "raylib.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif

// Avoid name collisions between the Win32 API and raylib in this translation
// unit.  raylib is already included above; the macros only rename the Windows
// declarations.
#define Rectangle WinRectangle
#define CloseWindow WinCloseWindow
#define ShowCursor WinShowCursor

#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include <wrl/client.h>

#undef Rectangle
#undef CloseWindow
#undef ShowCursor
#ifdef DrawText
#undef DrawText
#endif
#ifdef DrawTextEx
#undef DrawTextEx
#endif
#ifdef LoadImage
#undef LoadImage
#endif

#include <atomic>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

namespace video_intro_detail {

using Microsoft::WRL::ComPtr;

// ---------------------------------------------------------------------------
// Audio feed shared with the raylib audio thread
// ---------------------------------------------------------------------------
struct AudioFeed {
    std::vector<short> pcm;             // interleaved 16-bit PCM
    int channels = 2;
    size_t frames = 0;                  // total frames (not samples)
    std::atomic<size_t> cursor{0};      // next frame handed to the audio device
    std::atomic<bool> done{false};
};

static AudioFeed g_feed;

static void audioCallback(void* bufferData, unsigned int frameCount) {
    short* out = static_cast<short*>(bufferData);
    if (!out || g_feed.channels <= 0) return;

    const size_t pos = g_feed.cursor.load(std::memory_order_relaxed);
    const size_t available = (pos < g_feed.frames) ? (g_feed.frames - pos) : 0;
    const size_t n = std::min<size_t>((size_t)frameCount, available);
    const size_t ch = (size_t)g_feed.channels;

    if (n > 0) {
        std::memcpy(out, g_feed.pcm.data() + pos * ch,
                    n * ch * sizeof(short));
    }
    if (n < (size_t)frameCount) {
        std::memset(out + n * ch, 0,
                    ((size_t)frameCount - n) * ch * sizeof(short));
    }

    g_feed.cursor.store(pos + n, std::memory_order_relaxed);
    if (pos + n >= g_feed.frames) g_feed.done.store(true, std::memory_order_relaxed);
}

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------
static std::wstring widePath(const char* path) {
    if (!path || !*path) return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, path, -1, nullptr, 0);
    if (n <= 1) return std::wstring();
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, path, -1, &w[0], n);
    w.resize((size_t)n - 1);
    return w;
}

// Decode the complete audio track to 16-bit PCM once.  The intro is short, so
// keeping it in memory avoids a second decoder, gap-free playback and any
// temporary file next to the game.
static bool decodeAudio(const std::wstring& path, std::vector<short>& pcm,
                        int& sampleRate, int& channels) {
    if (path.empty()) return false;

    ComPtr<IMFByteStream> stream;
    if (FAILED(MFCreateFile(MF_ACCESSMODE_READ, MF_OPENMODE_FAIL_IF_NOT_EXIST,
                            MF_FILEFLAGS_NONE, path.c_str(), &stream))) {
        return false;
    }

    ComPtr<IMFSourceReader> reader;
    if (FAILED(MFCreateSourceReaderFromByteStream(stream.Get(), nullptr, &reader))) {
        return false;
    }

    ComPtr<IMFMediaType> type;
    if (FAILED(MFCreateMediaType(&type))) return false;
    type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
    type->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
    if (FAILED(reader->SetCurrentMediaType(MF_SOURCE_READER_FIRST_AUDIO_STREAM,
                                           nullptr, type.Get()))) {
        return false;
    }

    ComPtr<IMFMediaType> actual;
    if (FAILED(reader->GetCurrentMediaType(MF_SOURCE_READER_FIRST_AUDIO_STREAM,
                                           &actual))) {
        return false;
    }

    UINT32 rate = 0, ch = 0, bits = 0;
    actual->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, &rate);
    actual->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS, &ch);
    actual->GetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, &bits);
    if (rate == 0 || ch == 0 || ch > 2 || bits != 16) return false;

    sampleRate = (int)rate;
    channels = (int)ch;

    for (;;) {
        DWORD flags = 0;
        LONGLONG timestamp = 0;
        ComPtr<IMFSample> sample;
        HRESULT hr = reader->ReadSample(MF_SOURCE_READER_FIRST_AUDIO_STREAM, 0,
                                        nullptr, &flags, &timestamp, &sample);
        if (FAILED(hr) || (flags & MF_SOURCE_READERF_ENDOFSTREAM)) break;
        if (!sample) continue;

        ComPtr<IMFMediaBuffer> buffer;
        if (FAILED(sample->ConvertToContiguousBuffer(&buffer))) continue;

        BYTE* data = nullptr;
        DWORD maxLen = 0, length = 0;
        if (FAILED(buffer->Lock(&data, &maxLen, &length))) continue;
        if (data && length >= sizeof(short)) {
            size_t samples = length / sizeof(short);
            samples -= samples % (size_t)channels;
            const short* src = reinterpret_cast<const short*>(data);
            pcm.insert(pcm.end(), src, src + samples);
        }
        buffer->Unlock();
    }

    if (channels > 0) pcm.resize(pcm.size() - (pcm.size() % (size_t)channels));
    return !pcm.empty();
}

// ---------------------------------------------------------------------------
// Video player
// ---------------------------------------------------------------------------
class Player {
public:
    ~Player() { close(); }

    bool open(const char* path, float volume, bool allowAudio) {
        close();
        std::wstring wpath = widePath(path);
        if (wpath.empty()) return false;

        if (!openVideo(wpath)) { close(); return false; }
        if (!decodeNext()) { close(); return false; }

        // Start audio only after the first picture is ready, so the sound and
        // the opening frame begin together.
        if (allowAudio) openAudio(wpath, volume);
        startWall = GetTime();
        lastTime = 0.0;
        lastCursor = 0;
        lastSyncWall = startWall;
        return true;
    }

    // Presentation clock.  The audio device is the master clock, interpolated
    // between callbacks so the picture still updates at the display rate.
    double clock() {
        const double now = GetTime();
        if (!audioValid) return now - startWall;

        const size_t cursor = g_feed.cursor.load(std::memory_order_relaxed);
        if (cursor != lastCursor) {
            lastCursor = cursor;
            lastSyncWall = now;
        }

        double t = (double)cursor / (double)audioRate
                 - (double)audioBufferFrames / (double)audioRate
                 + (now - lastSyncWall);
        if (t < lastTime) t = lastTime;
        if (t < 0.0) t = 0.0;
        lastTime = t;

        // Safety net: if the audio device never starts, the intro must not
        // freeze on its first frame.
        if (lastCursor == 0 && now - startWall > 0.6) {
            double fallback = now - startWall;
            if (fallback > lastTime) t = lastTime = fallback;
        }
        return t;
    }

    void update(double t) {
        while (havePending && pendingPts <= t + 0.0005) {
            if (frameTex.id) UpdateTexture(frameTex, rgba.data());
            hasFrame = true;
            lastPresentedPts = pendingPts;
            lastPresentedDur = pendingDur;
            havePending = false;
            if (!decodeNext()) break;
        }
    }

    bool finished(double t) const {
        if (!hasFrame) return true;
        if (!eos || havePending) return false;
        return t >= endTime() - 0.002;
    }

    double endTime() const {
        double end = hasFrame ? (lastPresentedPts + lastPresentedDur) : 0.0;
        if (audioValid && audioRate > 0) {
            end = std::max(end, (double)g_feed.frames / (double)audioRate);
        }
        return end;
    }

    void draw() const {
        if (!frameTex.id) return;
        const float sw = (float)GetScreenWidth();
        const float sh = (float)GetScreenHeight();
        const float scale = std::min(sw / (float)frameTex.width,
                                     sh / (float)frameTex.height);
        const float dw = (float)frameTex.width * scale;
        const float dh = (float)frameTex.height * scale;
        Rectangle dst = {(sw - dw) * 0.5f, (sh - dh) * 0.5f, dw, dh};
        Rectangle src = {0, 0, (float)frameTex.width, (float)frameTex.height};
        DrawTexturePro(frameTex, src, dst, Vector2{0, 0}, 0.0f, WHITE);
    }

    void close() {
        if (audioValid) {
            StopAudioStream(audioStream);
            SetAudioStreamCallback(audioStream, nullptr);
            UnloadAudioStream(audioStream);
            audioValid = false;
        }
        audioStream = AudioStream{0};

        // The stream is stopped before the PCM vector is released.
        g_feed.pcm.clear();
        g_feed.pcm.shrink_to_fit();
        g_feed.frames = 0;
        g_feed.cursor.store(0, std::memory_order_relaxed);
        g_feed.done.store(false, std::memory_order_relaxed);

        if (frameTex.id) { UnloadTexture(frameTex); frameTex = Texture2D{0}; }
        rgba.clear();
        videoReader.Reset();
        eos = false;
        hasFrame = false;
        havePending = false;
        audioValid = false;
        audioRate = 0;
        audioBufferFrames = 0;
    }

private:
    bool openVideo(const std::wstring& path) {
        ComPtr<IMFByteStream> stream;
        if (FAILED(MFCreateFile(MF_ACCESSMODE_READ, MF_OPENMODE_FAIL_IF_NOT_EXIST,
                                MF_FILEFLAGS_NONE, path.c_str(), &stream))) {
            return false;
        }

        ComPtr<IMFAttributes> attrs;
        if (FAILED(MFCreateAttributes(&attrs, 1))) return false;
        attrs->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE);

        if (FAILED(MFCreateSourceReaderFromByteStream(stream.Get(), attrs.Get(),
                                                      &videoReader))) {
            return false;
        }

        ComPtr<IMFMediaType> type;
        if (FAILED(MFCreateMediaType(&type))) return false;
        type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        type->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32);
        if (FAILED(videoReader->SetCurrentMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM,
                                                    nullptr, type.Get()))) {
            return false;
        }

        ComPtr<IMFMediaType> actual;
        if (FAILED(videoReader->GetCurrentMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM,
                                                    &actual))) {
            return false;
        }

        UINT32 w = 0, h = 0;
        if (FAILED(MFGetAttributeSize(actual.Get(), MF_MT_FRAME_SIZE, &w, &h)) ||
            w == 0 || h == 0) {
            return false;
        }

        LONG stride = 0;
        if (FAILED(actual->GetUINT32(MF_MT_DEFAULT_STRIDE, (UINT32*)&stride)) ||
            stride == 0) {
            stride = (LONG)(w * 4);
        }

        width = (int)w;
        height = (int)h;
        sourceStride = stride;
        rgba.assign((size_t)width * (size_t)height * 4, 255);

        UINT32 num = 0, den = 0;
        if (SUCCEEDED(MFGetAttributeRatio(actual.Get(), MF_MT_FRAME_RATE, &num, &den)) &&
            num > 0 && den > 0) {
            defaultFrameDur = (double)den / (double)num;
        }

        Image image = GenImageColor(width, height, BLACK);
        frameTex = LoadTextureFromImage(image);
        UnloadImage(image);
        if (!frameTex.id) return false;
        SetTextureFilter(frameTex, TEXTURE_FILTER_BILINEAR);
        return true;
    }

    void openAudio(const std::wstring& path, float volume) {
        std::vector<short> pcm;
        int rate = 0, ch = 0;
        if (!decodeAudio(path, pcm, rate, ch)) return;

        g_feed.pcm.swap(pcm);
        g_feed.channels = ch;
        g_feed.frames = g_feed.pcm.size() / (size_t)ch;
        g_feed.cursor.store(0, std::memory_order_relaxed);
        g_feed.done.store(false, std::memory_order_relaxed);

        // A 2048-frame buffer keeps the audio latency small while giving the
        // decoder thread plenty of room.  The old default is restored at once
        // so it cannot affect any later streams.
        SetAudioStreamBufferSizeDefault(2048);
        audioStream = LoadAudioStream((unsigned int)rate, 16, (unsigned int)ch);
        SetAudioStreamBufferSizeDefault(4096);
        if (!IsAudioStreamValid(audioStream)) return;

        audioRate = rate;
        audioBufferFrames = 2048;
        SetAudioStreamCallback(audioStream, audioCallback);
        SetAudioStreamVolume(audioStream, std::max(0.0f, std::min(1.0f, volume)));
        PlayAudioStream(audioStream);
        audioValid = true;
    }

    bool decodeNext() {
        if (eos) return false;

        for (int guard = 0; guard < 16; ++guard) {
            DWORD flags = 0;
            LONGLONG timestamp = 0;
            ComPtr<IMFSample> sample;
            HRESULT hr = videoReader->ReadSample(MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0,
                                                 nullptr, &flags, &timestamp, &sample);
            if (FAILED(hr) || (flags & (MF_SOURCE_READERF_ENDOFSTREAM | MF_SOURCE_READERF_ERROR))) {
                eos = true;
                return false;
            }
            if (!sample) continue;   // stream tick / gap

            LONGLONG duration = 0;
            sample->GetSampleDuration(&duration);
            if (duration <= 0) duration = (LONGLONG)(defaultFrameDur * 10000000.0);

            if (!copySample(sample.Get())) { eos = true; return false; }

            pendingPts = (double)timestamp / 10000000.0;
            pendingDur = (double)duration / 10000000.0;
            if (pendingDur <= 0.0) pendingDur = defaultFrameDur > 0.0 ? defaultFrameDur : 1.0 / 60.0;
            havePending = true;
            return true;
        }
        return false;
    }

    bool copySample(IMFSample* sample) {
        ComPtr<IMFMediaBuffer> buffer;
        if (FAILED(sample->ConvertToContiguousBuffer(&buffer))) return false;

        BYTE* data = nullptr;
        DWORD maxLen = 0, length = 0;
        if (FAILED(buffer->Lock(&data, &maxLen, &length))) return false;

        bool ok = false;
        const int absStride = sourceStride < 0 ? -sourceStride : sourceStride;
        const int rows = absStride > 0 ? (int)(length / (DWORD)absStride) : 0;
        if (data && rows >= height && width > 0) {
            for (int y = 0; y < height; ++y) {
                int srcRow = (sourceStride < 0) ? (rows - 1 - y) : y;
                const BYTE* src = data + (size_t)srcRow * (size_t)absStride;
                unsigned char* dst = rgba.data() + (size_t)y * (size_t)width * 4;
                for (int x = 0; x < width; ++x) {
                    dst[x * 4 + 0] = src[x * 4 + 2];   // Media Foundation RGB32 is BGRA
                    dst[x * 4 + 1] = src[x * 4 + 1];
                    dst[x * 4 + 2] = src[x * 4 + 0];
                    dst[x * 4 + 3] = 255;
                }
            }
            ok = true;
        }

        buffer->Unlock();
        return ok;
    }

    ComPtr<IMFSourceReader> videoReader;
    Texture2D frameTex{0};
    std::vector<unsigned char> rgba;

    int width = 0, height = 0;
    LONG sourceStride = 0;
    double defaultFrameDur = 1.0 / 60.0;

    bool eos = false, hasFrame = false, havePending = false;
    double pendingPts = 0.0, pendingDur = 0.0;
    double lastPresentedPts = 0.0, lastPresentedDur = 0.0;

    AudioStream audioStream{0};
    bool audioValid = false;
    int audioRate = 0;
    int audioBufferFrames = 0;
    size_t lastCursor = 0;
    double lastSyncWall = 0.0;
    double startWall = 0.0;
    double lastTime = 0.0;
};

// Play the cinematic once.  Returns false only when the user closed the window
// while it was playing; a missing or unreadable video is skipped silently so
// the game can still start.
static bool play(const char* path, float volume, bool audioAvailable) {
    if (!path || !*path || !FileExists(path)) return true;

    HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool uninitCom = SUCCEEDED(com);
    if (FAILED(MFStartup(MF_VERSION, MFSTARTUP_FULL))) {
        if (uninitCom) CoUninitialize();
        return true;
    }

    bool continueToMenu = true;
    {
        Player player;
        if (player.open(path, volume, audioAvailable)) {
            SetTargetFPS(60);   // smooth 60 fps intro; applyDisplay() restores the game's cap
            while (!WindowShouldClose()) {
                if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER) ||
                    IsKeyPressed(KEY_ESCAPE)) {
                    break;      // ENTER / ESC skip immediately
                }

                const double t = player.clock();
                player.update(t);

                BeginDrawing();
                ClearBackground(BLACK);
                player.draw();
                EndDrawing();

                if (player.finished(t)) break;
            }
            if (WindowShouldClose()) continueToMenu = false;
            player.close();
        }
    }

    MFShutdown();
    if (uninitCom) CoUninitialize();
    return continueToMenu;
}

} // namespace video_intro_detail

bool PlayIntroVideo(const char* path, float volume, bool audioAvailable) {
    return video_intro_detail::play(path, volume, audioAvailable);
}
