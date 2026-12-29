// Copyright BLACK ENTRY Studio. All Rights Reserved.

#include "Environment/BlackEntryDoorActor.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "UObject/ConstructorHelpers.h"

ABlackEntryDoorActor::ABlackEntryDoorActor()
{
	PrimaryActorTick.bCanEverTick = true;

	HingePivot = CreateDefaultSubobject<USceneComponent>(TEXT("HingePivot"));
	RootComponent = HingePivot;

	DoorMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DoorMesh"));
	DoorMesh->SetupAttachment(HingePivot);

	// Default cube mesh scaled to standard facility door proportions (105cm wide x 10cm thick x 220cm high)
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeMesh.Succeeded())
	{
		DoorMesh->SetStaticMesh(CubeMesh.Object);
		DoorMesh->SetRelativeLocation(FVector(52.5f, 0.0f, 110.0f));
		DoorMesh->SetRelativeScale3D(FVector(1.05f, 0.10f, 2.20f));
	}
}

void ABlackEntryDoorActor::BeginPlay()
{
	Super::BeginPlay();
	CurrentYaw = bIsOpen ? OpenAngle : 0.0f;
	HingePivot->SetRelativeRotation(FRotator(0.0f, CurrentYaw, 0.0f));
}

void ABlackEntryDoorActor::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (RattleTime > 0.0f)
	{
		RattleTime = FMath::Max(0.0f, RattleTime - DeltaTime);
		const float RattleYaw = FMath::Sin(RattleTime * 48.0f) * 2.2f * (RattleTime / 0.35f);
		HingePivot->SetRelativeRotation(FRotator(0.0f, CurrentYaw + RattleYaw, 0.0f));
		return;
	}

	const float TargetYaw = bIsOpen ? OpenAngle : 0.0f;
	if (!FMath::IsNearlyEqual(CurrentYaw, TargetYaw, 0.05f))
	{
		CurrentYaw = FMath::FInterpTo(CurrentYaw, TargetYaw, DeltaTime, SwingSpeed);
		HingePivot->SetRelativeRotation(FRotator(0.0f, CurrentYaw, 0.0f));
	}
}

FText ABlackEntryDoorActor::GetInteractionPrompt_Implementation() const
{
	if (bLocked)
	{
		return LockedPrompt;
	}
	return bIsOpen ? ClosePrompt : OpenPrompt;
}

bool ABlackEntryDoorActor::CanInteract_Implementation(AActor* Interactor) const
{
	return Interactor != nullptr;
}

bool ABlackEntryDoorActor::Interact_Implementation(AActor* Interactor)
{
	if (bLocked)
	{
		RattleTime = 0.35f;
		return false;
	}

	bIsOpen = !bIsOpen;
	return true;
}
