// Copyright Epic Games, Inc. All Rights Reserved.

#include "BlackEntryVerticalSliceGameMode.h"

#include "BlackEntryFirstPersonCharacter.h"
#include "BlackEntryInteractiveActor.h"
#include "BlackEntryMissionManager.h"
#include "BlackEntryVerticalSliceController.h"
#include "BlackEntryVerticalSliceHUD.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"

ABlackEntryVerticalSliceGameMode::ABlackEntryVerticalSliceGameMode()
{
	DefaultPawnClass = ABlackEntryFirstPersonCharacter::StaticClass();
	PlayerControllerClass = ABlackEntryVerticalSliceController::StaticClass();
	HUDClass = ABlackEntryVerticalSliceHUD::StaticClass();
}

void ABlackEntryVerticalSliceGameMode::BeginPlay()
{
	Super::BeginPlay();
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// The saved map owns the greybox geometry, interactive props, mission
	// manager, and environment. Do not spawn a replacement level here: doing so
	// would hide a missing .umap and create duplicate actors when the map exists.
	TArray<AActor*> Managers;
	UGameplayStatics::GetAllActorsOfClass(World, ABlackEntryMissionManager::StaticClass(), Managers);
	if (Managers.Num() == 0)
	{
		UE_LOG(LogTemp, Error, TEXT("BLACK ENTRY map must contain BlackEntryMissionManager."));
	}

	TArray<AActor*> Interactables;
	UGameplayStatics::GetAllActorsOfClass(World, ABlackEntryInteractiveActor::StaticClass(), Interactables);
	if (Interactables.Num() == 0)
	{
		UE_LOG(LogTemp, Error, TEXT("BLACK ENTRY map must contain the telephone and console interactive actors."));
	}
}
