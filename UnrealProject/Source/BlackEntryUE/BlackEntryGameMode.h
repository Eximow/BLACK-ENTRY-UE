// Copyright Epic Games, Inc. All Rights Reserved.
// BlackEntry - Game mode for the sample scene.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "BlackEntryGameMode.generated.h"

/**
 * Default game mode for the BlackEntry sample scene.
 * Ensures a ABlackEntryEnvironment (sky, sun, lighting, fog, ground) exists so
 * any blank/fresh level still demonstrates the upgraded graphics.
 */
UCLASS()
class BLACKENTRYUE_API ABlackEntryGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ABlackEntryGameMode();

protected:
	virtual void BeginPlay() override;
};
