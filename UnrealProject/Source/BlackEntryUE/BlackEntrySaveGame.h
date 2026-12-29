// Copyright Epic Games, Inc. All Rights Reserved.
// Plain-data save schema for the self-authored vertical slice.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "BlackEntrySaveGame.generated.h"

UCLASS()
class BLACKENTRYUE_API UBlackEntrySaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY()
	int32 Version = 1;

	UPROPERTY()
	int32 MissionStage = 0;

	UPROPERTY()
	bool bPhoneAnswered = false;
};
