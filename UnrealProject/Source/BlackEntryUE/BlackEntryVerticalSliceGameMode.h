// Copyright Epic Games, Inc. All Rights Reserved.
// Game mode for the self-authored, non-final vertical slice.
// World geometry and gameplay actors are authored in the saved BlackEntryStation map.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "BlackEntryVerticalSliceGameMode.generated.h"

UCLASS()
class BLACKENTRYUE_API ABlackEntryVerticalSliceGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ABlackEntryVerticalSliceGameMode();

protected:
	virtual void BeginPlay() override;
};
