// Copyright Epic Games, Inc. All Rights Reserved.

#include "BlackEntryVerticalSliceHUD.h"

#include "BlackEntryFirstPersonCharacter.h"
#include "BlackEntryMissionManager.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Kismet/GameplayStatics.h"

void ABlackEntryVerticalSliceHUD::DrawHUD()
{
	Super::DrawHUD();
	if (!Canvas)
	{
		return;
	}

	if (ABlackEntryMissionManager* Mission = Cast<ABlackEntryMissionManager>(
		UGameplayStatics::GetActorOfClass(this, ABlackEntryMissionManager::StaticClass())))
	{
		if (GEngine && GEngine->GetMediumFont())
		{
			DrawText(Mission->GetObjectiveText().ToString(), FLinearColor::White,
				24.f, 24.f, GEngine->GetMediumFont(), 1.0f, false);
		}
	}

	if (ABlackEntryFirstPersonCharacter* Player = Cast<ABlackEntryFirstPersonCharacter>(GetOwningPawn()))
	{
		const FText Prompt = Player->GetInteractionPrompt();
		if (!Prompt.IsEmpty() && GEngine && GEngine->GetMediumFont())
		{
			DrawText(Prompt.ToString(), FLinearColor::White,
				24.f, 76.f, GEngine->GetMediumFont(), 1.0f, false);
		}
	}
}
