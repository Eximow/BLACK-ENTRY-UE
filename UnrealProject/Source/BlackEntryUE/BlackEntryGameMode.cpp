// Copyright Epic Games, Inc. All Rights Reserved.
// BlackEntry - Game mode for the sample scene.

#include "BlackEntryGameMode.h"

#include "BlackEntryCharacter.h"
#include "BlackEntryPlayerController.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "SampleScene/BlackEntryEnvironment.h"

ABlackEntryGameMode::ABlackEntryGameMode()
{
	DefaultPawnClass = ABlackEntryCharacter::StaticClass();
	PlayerControllerClass = ABlackEntryPlayerController::StaticClass();
}

void ABlackEntryGameMode::BeginPlay()
{
	Super::BeginPlay();

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// Guarantee the sample environment (sky / sun / lighting / fog / ground)
	// is present even on an otherwise empty level. A level that already has
	// this actor keeps its own instance and editable settings.
	TArray<AActor*> ExistingEnvironments;
	UGameplayStatics::GetAllActorsOfClass(World, ABlackEntryEnvironment::StaticClass(), ExistingEnvironments);
	if (ExistingEnvironments.Num() == 0)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		World->SpawnActor<ABlackEntryEnvironment>(
			FVector::ZeroVector,
			FRotator::ZeroRotator,
			Params);
	}
}
