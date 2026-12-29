#pragma once
#include "graphics/D3DContext.h"
#include "graphics/Renderer.h"
#include "player/PlayerController.h"
#include "world/PoliceStation.h"
#include <string>

namespace be {

class QARunner {
public:
    static int RunAutomatedQA(D3DContext& ctx, Renderer& renderer, StationWorld& world, const std::wstring& outDir);
};

} // namespace be
