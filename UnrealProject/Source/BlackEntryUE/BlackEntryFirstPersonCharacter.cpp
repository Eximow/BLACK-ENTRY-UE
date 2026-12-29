// Copyright Epic Games, Inc. All Rights Reserved.

#include "BlackEntryFirstPersonCharacter.h"

#include "BlackEntryInteractiveActor.h"
#include "Camera/CameraComponent.h"
#include "CollisionQueryParams.h"
#include "Components/CapsuleComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/EngineTypes.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"

ABlackEntryFirstPersonCharacter::ABlackEntryFirstPersonCharacter()
{
	PrimaryActorTick.bCanEverTick = true;

	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = true;
	bUseControllerRotationRoll = false;

	if (GetCharacterMovement())
	{
		GetCharacterMovement()->bOrientRotationToMovement = false;
		GetCharacterMovement()->MaxWalkSpeed = 400.f;
		GetCharacterMovement()->JumpZVelocity = 500.f;
	}

	// The sample body is not used in the first-person vertical slice.
	GetMesh()->SetVisibility(false, true);
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	FirstPersonCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FirstPersonCamera"));
	FirstPersonCamera->SetupAttachment(GetCapsuleComponent());
	FirstPersonCamera->SetRelativeLocation(FVector(0.f, 0.f, 70.f));
	FirstPersonCamera->bUsePawnControlRotation = true;
	FirstPersonCamera->FieldOfView = 75.f;
}

void ABlackEntryFirstPersonCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UpdateFocus();
}

void ABlackEntryFirstPersonCharacter::UpdateFocus()
{
	FocusedInteractable = nullptr;
	if (!GetWorld() || !FirstPersonCamera)
	{
		return;
	}

	const FVector TraceStart = FirstPersonCamera->GetComponentLocation();
	const FVector TraceEnd = TraceStart + FirstPersonCamera->GetForwardVector() * 250.f;
	FHitResult Hit;
	FCollisionQueryParams Params(TEXT("BlackEntryInteraction"), false, this);
	if (!GetWorld()->LineTraceSingleByChannel(Hit, TraceStart, TraceEnd, ECC_Visibility, Params))
	{
		return;
	}

	AActor* HitActor = Hit.GetActor();
	if (!HitActor && Hit.GetComponent())
	{
		HitActor = Hit.GetComponent()->GetOwner();
	}
	FocusedInteractable = Cast<ABlackEntryInteractiveActor>(HitActor);
}

void ABlackEntryFirstPersonCharacter::TryInteract()
{
	UpdateFocus();
	if (FocusedInteractable)
	{
		FocusedInteractable->Interact(this);
	}
}

FText ABlackEntryFirstPersonCharacter::GetInteractionPrompt() const
{
	return FocusedInteractable ? FocusedInteractable->GetPrompt() : FText::GetEmpty();
}
