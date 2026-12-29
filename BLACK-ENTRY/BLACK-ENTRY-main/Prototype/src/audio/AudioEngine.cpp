#include "audio/AudioEngine.h"
#include "audio/PhoneCall.h"
#include <mmsystem.h>
#include <algorithm>
#include <cmath>

namespace be {

namespace {
constexpr uint32_t kSampleRate = 22050;
constexpr float kPi = 3.14159265359f;

bool CreateAudioEngine(ComPtr<IXAudio2>& audio, HMODULE& module) {
    using CreateFn = HRESULT (WINAPI*)(IXAudio2**, UINT32, XAUDIO2_PROCESSOR);
    const wchar_t* dlls[] = {L"XAudio2_9.dll", L"XAudio2_8.dll", L"xaudio2_9redist.dll"};
    for (const wchar_t* dll : dlls) {
        HMODULE candidate = LoadLibraryW(dll);
        if (!candidate) continue;
        auto create = reinterpret_cast<CreateFn>(GetProcAddress(candidate, "XAudio2Create"));
        if (create && SUCCEEDED(create(&audio, 0, XAUDIO2_DEFAULT_PROCESSOR))) {
            module = candidate;
            return true;
        }
        audio.Reset();
        FreeLibrary(candidate);
    }
    return false;
}

inline float RandBipolar(uint32_t& s) {
    s = s * 1664525u + 1013904223u;
    return (static_cast<float>(s >> 16) / 32768.0f) - 1.0f;
}

int B64Value(char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

std::vector<int16_t> DecodePhoneAudio() {
    std::vector<int16_t> pcm;
    pcm.reserve(kPhoneAudioSamples);
    int bits = 0, count = 0;
    for (unsigned chunk = 0; chunk < kPhoneAudioChunks; ++chunk) {
        for (const char* p = kPhoneAudioBase64[chunk]; *p; ++p) {
            int v = B64Value(*p);
            if (v < 0) continue;
            bits = (bits << 6) | v; count += 6;
            if (count >= 8) {
                count -= 8;
                int b = (bits >> count) & 255;
                pcm.push_back(static_cast<int16_t>((b - 128) * 256));
                bits &= (1 << count) - 1;
            }
        }
    }
    return pcm;
}
} // namespace

bool AudioEngine::Init() {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    // Some headless drivers expose XAudio2 but crash when there is no playback endpoint.
    if (waveOutGetNumDevs() == 0) return false;
    if (!CreateAudioEngine(m_xaudio, m_audioModule)) return false;
    if (FAILED(m_xaudio->CreateMasteringVoice(&m_master))) {
        m_xaudio.Reset();
        FreeLibrary(m_audioModule); m_audioModule = nullptr;
        return false;
    }

    WAVEFORMATEX wfx{};
    wfx.wFormatTag = WAVE_FORMAT_PCM;
    wfx.nChannels = 1;
    wfx.nSamplesPerSec = kSampleRate;
    wfx.wBitsPerSample = 16;
    wfx.nBlockAlign = 2;
    wfx.nAvgBytesPerSec = kSampleRate * 2;

    // 1. Subtle 60Hz/120Hz fluorescent ballast hum + quiet indoor HVAC air tone
    uint32_t ambSamples = kSampleRate * 4;
    m_ambientPCM.resize(ambSamples);
    uint32_t rng = 12345u;
    float lp = 0.0f;
    for (uint32_t i = 0; i < ambSamples; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        float hum = std::sin(2.0f * kPi * 60.0f * t) * 0.24f +
                    std::sin(2.0f * kPi * 120.0f * t) * 0.13f +
                    std::sin(2.0f * kPi * 180.0f * t) * 0.04f;
        float white = RandBipolar(rng);
        lp = lp * 0.96f + white * 0.04f;
        float sig = (hum * 0.032f + lp * 0.075f);
        m_ambientPCM[i] = static_cast<int16_t>(std::clamp(sig, -0.95f, 0.95f) * 32767.0f);
    }
    if (SUCCEEDED(m_xaudio->CreateSourceVoice(&m_ambientVoice, &wfx))) {
        XAUDIO2_BUFFER buf{};
        buf.AudioBytes = static_cast<UINT32>(m_ambientPCM.size() * sizeof(int16_t));
        buf.pAudioData = reinterpret_cast<const BYTE*>(m_ambientPCM.data());
        buf.LoopCount = XAUDIO2_LOOP_INFINITE;
        m_ambientVoice->SubmitSourceBuffer(&buf);
        m_ambientVoice->SetVolume(0.42f);
        m_ambientVoice->Start(0);
    }

    // 2. Surface-specific footsteps
    for (int s = 0; s < 4; ++s) {
        uint32_t len = static_cast<uint32_t>(kSampleRate * 0.16f);
        m_stepPCM[s].resize(len);
        float f0 = (s == SURFACE_CARPET) ? 92.0f : (s == SURFACE_CERAMIC ? 225.0f : (s == SURFACE_CONCRETE ? 180.0f : 168.0f));
        float decay = (s == SURFACE_CARPET) ? 28.0f : 38.0f;
        float noiseAmt = (s == SURFACE_CARPET) ? 0.18f : (s == SURFACE_CONCRETE ? 0.25f : 0.15f);
        float lpStep = 0.0f;
        for (uint32_t i = 0; i < len; ++i) {
            float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
            float env = std::exp(-t * decay);
            float thud = std::sin(2.0f * kPi * (f0 * std::exp(-t * 8.0f)) * t) * env;
            float n = RandBipolar(rng);
            lpStep = lpStep * 0.72f + n * 0.28f;
            float val = (thud * (s == SURFACE_CARPET ? 0.34f : 0.54f) + lpStep * noiseAmt * env) * 0.38f;
            m_stepPCM[s][i] = static_cast<int16_t>(std::clamp(val, -0.95f, 0.95f) * 32767.0f);
        }
        m_xaudio->CreateSourceVoice(&m_stepVoices[s], &wfx);
    }

    // 3. Tactical flashlight switch click
    for (int k = 0; k < 2; ++k) {
        uint32_t len = static_cast<uint32_t>(kSampleRate * 0.035f);
        m_clickPCM[k].resize(len);
        float fClick = (k == 1) ? 2100.0f : 1650.0f;
        for (uint32_t i = 0; i < len; ++i) {
            float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
            float env = std::exp(-t * 190.0f);
            float sig = (std::sin(2.0f * kPi * fClick * t) * 0.45f +
                         std::sin(2.0f * kPi * 420.0f * t) * 0.25f +
                         RandBipolar(rng) * 0.35f) * env * 0.55f;
            m_clickPCM[k][i] = static_cast<int16_t>(std::clamp(sig, -0.95f, 0.95f) * 32767.0f);
        }
    }
    m_xaudio->CreateSourceVoice(&m_clickVoice, &wfx);

    // 4. Three short electronic telephone pulses, distinct from the old mechanical bell.
    m_ringPCM.resize(kSampleRate * 3);
    for (size_t i = 0; i < m_ringPCM.size(); ++i) {
        float t = static_cast<float>(i) / kSampleRate;
        float local = t < 0.28f ? t : (t >= 0.37f && t < 0.65f ? t - 0.37f :
                      (t >= 0.76f && t < 1.04f ? t - 0.76f : -1.0f));
        float env = local < 0.0f ? 0.0f : std::sin(local / 0.28f * kPi);
        float carrier = std::sin(2.0f * kPi * 765.0f * t) + 0.46f * std::sin(2.0f * kPi * 1138.0f * t);
        float tremolo = 0.70f + 0.30f * std::sin(2.0f * kPi * 24.0f * t);
        m_ringPCM[i] = static_cast<int16_t>(carrier * env * tremolo * 0.18f * 32767.0f);
    }
    m_xaudio->CreateSourceVoice(&m_phoneVoice, &wfx);

    // 5. Elevator machinery and a short two-note arrival bell.
    m_motorPCM.resize(kSampleRate * 2);
    for (size_t i = 0; i < m_motorPCM.size(); ++i) {
        float t = static_cast<float>(i) / kSampleRate;
        float pulse = 0.65f + 0.35f * std::sin(2.0f * kPi * 7.0f * t);
        float motor = std::sin(2.0f * kPi * 48.0f * t) * 0.52f + std::sin(2.0f * kPi * 96.0f * t) * 0.22f +
                      std::sin(2.0f * kPi * 144.0f * t) * 0.10f + RandBipolar(rng) * 0.035f;
        m_motorPCM[i] = static_cast<int16_t>(motor * pulse * 0.18f * 32767.0f);
    }
    m_xaudio->CreateSourceVoice(&m_elevatorVoice, &wfx);
    m_dingPCM.resize(static_cast<size_t>(kSampleRate * 0.95f));
    for (size_t i = 0; i < m_dingPCM.size(); ++i) {
        float t = static_cast<float>(i) / kSampleRate;
        float first = std::sin(2.0f * kPi * 660.0f * t) * std::exp(-t * 5.0f);
        float second = t > 0.16f ? std::sin(2.0f * kPi * 990.0f * (t - 0.16f)) * std::exp(-(t - 0.16f) * 6.0f) : 0.0f;
        float attack = std::min(1.0f, t * 140.0f);
        m_dingPCM[i] = static_cast<int16_t>((first * 0.58f + second * 0.34f) * attack * 0.25f * 32767.0f);
    }
    m_xaudio->CreateSourceVoice(&m_dingVoice, &wfx);

    // 6: Rain on metal and a restrained diesel rumble for the moving SWAT transport.
    m_rainPCM.resize(kSampleRate * 4);
    float rainLow = 0.0f, rainHigh = 0.0f;
    for (size_t i = 0; i < m_rainPCM.size(); ++i) {
        float n = RandBipolar(rng); rainLow = rainLow * 0.87f + n * 0.13f; rainHigh = rainHigh * 0.35f + n * 0.65f;
        float drop = (i > 1000 && i < m_rainPCM.size() - 1000 && i % 719 == 0) ? 0.20f : 0.0f;
        float edge = std::min(1.0f, std::min(static_cast<float>(i), static_cast<float>(m_rainPCM.size() - 1 - i)) / 882.0f);
        m_rainPCM[i] = static_cast<int16_t>(std::clamp((rainLow * 0.34f + rainHigh * 0.15f + drop) * 0.65f * edge, -0.95f, 0.95f) * 32767.0f);
    }
    m_enginePCM.resize(kSampleRate * 2);
    for (size_t i = 0; i < m_enginePCM.size(); ++i) {
        float t = static_cast<float>(i) / kSampleRate;
        float pulse = 0.72f + 0.28f * std::sin(2.0f * kPi * 9.0f * t);
        float engine = std::sin(2.0f * kPi * 43.0f * t) * 0.52f + std::sin(2.0f * kPi * 86.0f * t) * 0.22f +
                       std::sin(2.0f * kPi * 129.0f * t) * 0.10f + RandBipolar(rng) * 0.025f;
        m_enginePCM[i] = static_cast<int16_t>(engine * pulse * 0.22f * 32767.0f);
    }
    m_xaudio->CreateSourceVoice(&m_rainVoice, &wfx);
    m_xaudio->CreateSourceVoice(&m_engineVoice, &wfx);

    WAVEFORMATEX dialogueFormat = wfx;
    dialogueFormat.nSamplesPerSec = kPhoneAudioRate;
    dialogueFormat.nAvgBytesPerSec = kPhoneAudioRate * 2;
    m_dialoguePCM = DecodePhoneAudio();
    m_xaudio->CreateSourceVoice(&m_dialogueVoice, &dialogueFormat);

    return true;
}

void AudioEngine::Shutdown() {
    if (m_phoneVoice) { m_phoneVoice->Stop(0); m_phoneVoice->DestroyVoice(); m_phoneVoice = nullptr; }
    if (m_dialogueVoice) { m_dialogueVoice->Stop(0); m_dialogueVoice->DestroyVoice(); m_dialogueVoice = nullptr; }
    if (m_elevatorVoice) { m_elevatorVoice->Stop(0); m_elevatorVoice->DestroyVoice(); m_elevatorVoice = nullptr; }
    if (m_dingVoice) { m_dingVoice->Stop(0); m_dingVoice->DestroyVoice(); m_dingVoice = nullptr; }
    if (m_rainVoice) { m_rainVoice->Stop(0); m_rainVoice->DestroyVoice(); m_rainVoice = nullptr; }
    if (m_engineVoice) { m_engineVoice->Stop(0); m_engineVoice->DestroyVoice(); m_engineVoice = nullptr; }
    if (m_ambientVoice) { m_ambientVoice->Stop(0); m_ambientVoice->DestroyVoice(); m_ambientVoice = nullptr; }
    if (m_clickVoice) { m_clickVoice->Stop(0); m_clickVoice->DestroyVoice(); m_clickVoice = nullptr; }
    for (int i = 0; i < 4; ++i) {
        if (m_stepVoices[i]) { m_stepVoices[i]->Stop(0); m_stepVoices[i]->DestroyVoice(); m_stepVoices[i] = nullptr; }
    }
    if (m_master) { m_master->DestroyVoice(); m_master = nullptr; }
    m_xaudio.Reset();
    if (m_audioModule) { FreeLibrary(m_audioModule); m_audioModule = nullptr; }
}

void AudioEngine::PlayFootstep(SurfaceType surface, bool isSprinting) {
    int idx = std::clamp(static_cast<int>(surface), 0, 3);
    IXAudio2SourceVoice* v = m_stepVoices[idx];
    if (!v) return;
    v->Stop(0);
    v->FlushSourceBuffers();
    v->SetVolume(isSprinting ? 1.05f : 0.85f);
    XAUDIO2_BUFFER buf{};
    buf.AudioBytes = static_cast<UINT32>(m_stepPCM[idx].size() * sizeof(int16_t));
    buf.pAudioData = reinterpret_cast<const BYTE*>(m_stepPCM[idx].data());
    buf.Flags = XAUDIO2_END_OF_STREAM;
    v->SubmitSourceBuffer(&buf);
    v->Start(0);
}

void AudioEngine::PlayFlashlightClick(bool turningOn) {
    if (!m_clickVoice) return;
    int idx = turningOn ? 1 : 0;
    m_clickVoice->Stop(0);
    m_clickVoice->FlushSourceBuffers();
    XAUDIO2_BUFFER buf{};
    buf.AudioBytes = static_cast<UINT32>(m_clickPCM[idx].size() * sizeof(int16_t));
    buf.pAudioData = reinterpret_cast<const BYTE*>(m_clickPCM[idx].data());
    buf.Flags = XAUDIO2_END_OF_STREAM;
    m_clickVoice->SubmitSourceBuffer(&buf);
    m_clickVoice->Start(0);
}

void AudioEngine::PlayPhoneRing() {
    if (!m_phoneVoice || m_ringPCM.empty()) return;
    m_phoneVoice->Stop(0); m_phoneVoice->FlushSourceBuffers();
    XAUDIO2_BUFFER buf{};
    buf.AudioBytes = static_cast<UINT32>(m_ringPCM.size() * sizeof(int16_t));
    buf.pAudioData = reinterpret_cast<const BYTE*>(m_ringPCM.data());
    buf.LoopCount = XAUDIO2_LOOP_INFINITE;
    m_phoneVoice->SetVolume(0.60f);
    m_phoneVoice->SubmitSourceBuffer(&buf); m_phoneVoice->Start(0);
}

void AudioEngine::StopPhoneRing() {
    if (!m_phoneVoice) return;
    m_phoneVoice->Stop(0); m_phoneVoice->FlushSourceBuffers();
}

void AudioEngine::PlayPhoneCall() {
    if (!m_dialogueVoice || m_dialoguePCM.empty()) return;
    m_dialogueVoice->Stop(0); m_dialogueVoice->FlushSourceBuffers();
    XAUDIO2_BUFFER buf{};
    buf.AudioBytes = static_cast<UINT32>(m_dialoguePCM.size() * sizeof(int16_t));
    buf.pAudioData = reinterpret_cast<const BYTE*>(m_dialoguePCM.data());
    buf.Flags = XAUDIO2_END_OF_STREAM;
    m_dialogueVoice->SetVolume(0.90f);
    m_dialogueVoice->SubmitSourceBuffer(&buf); m_dialogueVoice->Start(0);
}

void AudioEngine::StopPhoneCall() {
    if (!m_dialogueVoice) return;
    m_dialogueVoice->Stop(0); m_dialogueVoice->FlushSourceBuffers();
}

void AudioEngine::PlayElevatorMotor() {
    if (!m_elevatorVoice || m_motorPCM.empty()) return;
    m_elevatorVoice->Stop(0); m_elevatorVoice->FlushSourceBuffers();
    XAUDIO2_BUFFER buf{};
    buf.AudioBytes = static_cast<UINT32>(m_motorPCM.size() * sizeof(int16_t));
    buf.pAudioData = reinterpret_cast<const BYTE*>(m_motorPCM.data());
    buf.LoopCount = XAUDIO2_LOOP_INFINITE;
    m_elevatorVoice->SetVolume(0.52f);
    m_elevatorVoice->SubmitSourceBuffer(&buf); m_elevatorVoice->Start(0);
}

void AudioEngine::StopElevatorMotor() {
    if (!m_elevatorVoice) return;
    m_elevatorVoice->Stop(0); m_elevatorVoice->FlushSourceBuffers();
}

void AudioEngine::PlayElevatorDing() {
    if (!m_dingVoice || m_dingPCM.empty()) return;
    m_dingVoice->Stop(0); m_dingVoice->FlushSourceBuffers();
    XAUDIO2_BUFFER buf{};
    buf.AudioBytes = static_cast<UINT32>(m_dingPCM.size() * sizeof(int16_t));
    buf.pAudioData = reinterpret_cast<const BYTE*>(m_dingPCM.data());
    buf.Flags = XAUDIO2_END_OF_STREAM;
    m_dingVoice->SetVolume(0.62f);
    m_dingVoice->SubmitSourceBuffer(&buf); m_dingVoice->Start(0);
}

void AudioEngine::SetWeather(bool raining, float transportSpeed) {
    if (m_rainVoice && raining != m_rainPlaying) {
        m_rainPlaying = raining;
        m_rainVoice->Stop(0); m_rainVoice->FlushSourceBuffers();
        if (raining && !m_rainPCM.empty()) {
            XAUDIO2_BUFFER buf{}; buf.AudioBytes = static_cast<UINT32>(m_rainPCM.size() * sizeof(int16_t));
            buf.pAudioData = reinterpret_cast<const BYTE*>(m_rainPCM.data()); buf.LoopCount = XAUDIO2_LOOP_INFINITE;
            m_rainVoice->SetVolume(0.48f); m_rainVoice->SubmitSourceBuffer(&buf); m_rainVoice->Start(0);
        }
    }
    bool engine = transportSpeed > 0.10f;
    if (m_engineVoice && engine != m_enginePlaying) {
        m_enginePlaying = engine;
        m_engineVoice->Stop(0); m_engineVoice->FlushSourceBuffers();
        if (engine && !m_enginePCM.empty()) {
            XAUDIO2_BUFFER buf{}; buf.AudioBytes = static_cast<UINT32>(m_enginePCM.size() * sizeof(int16_t));
            buf.pAudioData = reinterpret_cast<const BYTE*>(m_enginePCM.data()); buf.LoopCount = XAUDIO2_LOOP_INFINITE;
            m_engineVoice->SubmitSourceBuffer(&buf); m_engineVoice->Start(0);
        }
    }
    if (m_engineVoice && engine) {
        m_engineVoice->SetVolume(0.18f + std::min(transportSpeed / 6.0f, 1.0f) * 0.42f);
        m_engineVoice->SetFrequencyRatio(0.85f + std::min(transportSpeed / 6.0f, 1.0f) * 0.30f);
    }
}

bool AudioEngine::HasPhoneCallAudio() {
    auto pcm = DecodePhoneAudio();
    if (pcm.size() != kPhoneAudioSamples || kPhoneDialogueCount < 8 || kPhoneCallDuration < 40.0f) return false;
    int active = 0;
    for (size_t i = 0; i < pcm.size(); i += 97) if (std::abs(pcm[i]) > 500) ++active;
    return active > 1000;
}

} // namespace be
