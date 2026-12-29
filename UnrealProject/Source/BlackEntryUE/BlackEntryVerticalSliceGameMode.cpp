// Copyright Epic Games, Inc. All Rights Reserved.

#include "BlackEntryVerticalSliceGameMode.h"

#include "BlackEntryFirstPersonCharacter.h"
#include "BlackEntryMissionManager.h"
#include "BlackEntryVerticalSliceController.h"
#include "BlackEntryVerticalSliceHUD.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "SampleScene/BlackEntryEnvironment.h"
#include "Station/BlackEntryStation.h"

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

	TArray<AActor*> Existing;
	UGameplayStatics::GetAllActorsOfClass(World, ABlackEntryMissionManager::StaticClass(), Existing);
	if (Existing.Num() == 0)
	{
		World->SpawnActor<ABlackEntryMissionManager>(FVector::ZeroVector, FRotator::ZeroRotator);
	}

	Existing.Reset();
	UGameplayStatics::GetAllActorsOfClass(World, ABlackEntryStation::StaticClass(), Existing);
	ABlackEntryStation* Station = nullptr;
	if (Existing.Num() > 0)
	{
		Station = Cast<ABlackEntryStation>(Existing[0]);
	}
	else
	{
		Station = World->SpawnActor<ABlackEntryStation>(FVector::ZeroVector, FRotator::ZeroRotator);
	}

	Existing.Reset();
	UGameplayStatics::GetAllActorsOfClass(World, ABlackEntryEnvironment::StaticClass(), Existing);
	if (Existing.Num() == 0)
	{
		// Keep the sample ground below the station's greybox floor.
		World->SpawnActor<ABlackEntryEnvironment>(FVector(0.f, 0.f, -200.f), FRotator::ZeroRotator);
	}

	if (Station)
	{
		if (APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0))
		{
			PlayerPawn->SetActorLocation(Station->PlayerSpawnLocation);
			PlayerPawn->SetActorRotation(FRotator::ZeroRotator);
		}
	}
}
