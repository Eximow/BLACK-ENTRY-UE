// Copyright Epic Games, Inc. All Rights Reserved.

#include "BlackEntryInteractiveActor.h"

#include "BlackEntryMissionManager.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/ConstructorHelpers.h"

ABlackEntryInteractiveActor::ABlackEntryInteractiveActor()
{
	PrimaryActorTick.bCanEverTick = false;
	Prompt = NSLOCTEXT("BlackEntry", "DefaultInteraction", "Interact [E]");
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(RootComponent);
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Mesh->SetCollisionProfileName(TEXT("BlockAll"));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeMesh.Succeeded())
	{
		Mesh->SetStaticMesh(CubeMesh.Object);
	}
}

FText ABlackEntryInteractiveActor::GetPrompt() const
{
	return Prompt;
}

void ABlackEntryInteractiveActor::Interact(AActor*)
{
	if (!GetWorld() || InteractionId.IsNone())
	{
		return;
	}

	TArray<AActor*> Managers;
	UGameplayStatics::GetAllActorsOfClass(GetWorld(), ABlackEntryMissionManager::StaticClass(), Managers);
	for (AActor* Actor : Managers)
	{
		if (ABlackEntryMissionManager* Manager = Cast<ABlackEntryMissionManager>(Actor))
		{
			Manager->NotifyInteraction(InteractionId);
		}
	}
}
