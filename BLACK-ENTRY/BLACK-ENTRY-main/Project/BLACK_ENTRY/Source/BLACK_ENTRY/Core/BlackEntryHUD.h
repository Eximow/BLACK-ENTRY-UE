// Copyright BLACK ENTRY Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "BlackEntryHUD.generated.h"

/**
 * Minimal, non-intrusive diegetic HUD for BLACK ENTRY.
 * Draws only a subtle center focus dot and contextual interaction prompt when targeting an interactable.
 */
UCLASS()
class BLACK_ENTRY_API ABlackEntryHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;
};
