#pragma once
#include "world/PoliceStation.h"
#include <xaudio2.h>
#include <wrl/client.h>
#include <cstdint>
#include <vector>

namespace be {

using Microsoft::WRL::ComPtr;

class AudioEngine {
public:
    bool Init();
    void Shutdown();

    void PlayFootstep(SurfaceType surface, bool isSprinting = false);
    void PlayFlashlightClick(bool turningOn);
    void PlayPhoneRing();
    void StopPhoneRing();
    void PlayPhoneCall();
    void StopPhoneCall();
    void PlayElevatorMotor();
    void StopElevatorMotor();
    void PlayElevatorDing();
    void SetWeather(bool raining, float transportSpeed);
    static bool HasPhoneCallAudio();

private:
    ComPtr<IXAudio2> m_xaudio;
    HMODULE m_audioModule = nullptr;
    IXAudio2MasteringVoice* m_master = nullptr;
    IXAudio2SourceVoice* m_ambientVoice = nullptr;
    std::vector<int16_t> m_ambientPCM;

    IXAudio2SourceVoice* m_stepVoices[4]{};
    std::vector<int16_t> m_stepPCM[4];

    IXAudio2SourceVoice* m_clickVoice = nullptr;
    std::vector<int16_t> m_clickPCM[2];

    IXAudio2SourceVoice* m_phoneVoice = nullptr;
    IXAudio2SourceVoice* m_dialogueVoice = nullptr;
    IXAudio2SourceVoice* m_elevatorVoice = nullptr;
    IXAudio2SourceVoice* m_dingVoice = nullptr;
    IXAudio2SourceVoice* m_rainVoice = nullptr;
    IXAudio2SourceVoice* m_engineVoice = nullptr;
    bool m_rainPlaying = false;
    bool m_enginePlaying = false;
    std::vector<int16_t> m_rainPCM;
    std::vector<int16_t> m_enginePCM;
    std::vector<int16_t> m_ringPCM;
    std::vector<int16_t> m_dialoguePCM;
    std::vector<int16_t> m_motorPCM;
    std::vector<int16_t> m_dingPCM;
};

} // namespace be
