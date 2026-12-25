#include "App.h"

#include <xaudio2.h>

#include <algorithm>

namespace {
struct Voice {
    IXAudio2SourceVoice *source = nullptr;
    XAUDIO2_BUFFER buffer{};
};

// The files are plain PCM WAV: find the format and the samples.
Voice open(IXAudio2 *audio, const std::string &path) {
    Resource file = resource(path);
    const WAVEFORMATEX *format = nullptr;
    Voice voice;
    for (DWORD at = 12; at + 8 <= file.size;) {
        DWORD size = *reinterpret_cast<const UNALIGNED DWORD *>(file.data + at + 4);
        if (!memcmp(file.data + at, "fmt ", 4)) format = reinterpret_cast<const WAVEFORMATEX *>(file.data + at + 8);
        if (!memcmp(file.data + at, "data", 4)) {
            voice.buffer.pAudioData = file.data + at + 8;
            voice.buffer.AudioBytes = size;
        }
        at += 8 + size + (size & 1);
    }
    voice.buffer.Flags = XAUDIO2_END_OF_STREAM;
    PCMWAVEFORMAT plain;
    memcpy(&plain, format, sizeof plain);
    WAVEFORMATEX full{};
    memcpy(&full, &plain, sizeof plain);
    if (FAILED(audio->CreateSourceVoice(&voice.source, &full))) voice.source = nullptr;
    return voice;
}

IXAudio2 *audio() { // only once sounds are switched on; stays null on a computer without a sound device
    static IXAudio2 *engine = [] {
        IXAudio2 *a = nullptr;
        IXAudio2MasteringVoice *out;
        if (FAILED(XAudio2Create(&a, 0, XAUDIO2_DEFAULT_PROCESSOR)) || FAILED(a->CreateMasteringVoice(&out))) return static_cast<IXAudio2 *>(nullptr);
        return a;
    }();
    return engine;
}
} // namespace

void updateSounds(NekoCore *core, bool audible) {
    static std::map<std::string, Voice> voices;
    static float purr = 0;
    static double last = seconds();
    double now = seconds();
    float dt = float(now - last);
    last = now;

    bool on = audible && settings::get(L"sound", 0);
    while (const char *path = nk_next_sound(core)) {
        if (!on || !audio()) continue;
        if (!voices.count(path)) voices[path] = open(audio(), path);
        Voice &v = voices[path];
        if (!v.source) continue;
        v.source->Stop();
        v.source->FlushSourceBuffers();
        v.source->SubmitSourceBuffer(&v.buffer);
        v.source->SetVolume(0.5f);
        v.source->Start();
    }

    // Purring fades in and out.
    bool wants = on && nk_purring(core);
    if (!wants && purr <= 0) return;
    if (!audio()) return;
    Voice &v = voices["sounds/purr.wav"];
    if (!v.source) {
        v = open(audio(), "sounds/purr.wav");
        if (!v.source) return;
        v.buffer.LoopCount = XAUDIO2_LOOP_INFINITE;
        v.source->SubmitSourceBuffer(&v.buffer);
    }
    if (purr <= 0) v.source->Start();
    purr = std::min(1.f, std::max(0.f, purr + (wants ? dt / 1.5f : -dt)));
    v.source->SetVolume(0.35f * purr);
    if (purr <= 0) v.source->Stop();
}
