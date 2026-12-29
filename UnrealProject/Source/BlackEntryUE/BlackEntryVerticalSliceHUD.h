// Copyright Epic Games, Inc. All Rights Reserved.
// Temporary canvas HUD for the self-authored vertical slice; not final UMG.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "BlackEntryVerticalSliceHUD.generated.h"

UCLASS()
class BLACKENTRYUE_API ABlackEntryVerticalSliceHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;
};
