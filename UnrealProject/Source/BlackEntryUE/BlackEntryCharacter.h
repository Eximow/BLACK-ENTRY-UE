// Copyright Epic Games, Inc. All Rights Reserved.
// BlackEntry - Sample scene player character (migration skeleton).

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "BlackEntryCharacter.generated.h"

class UCameraComponent;
class USpringArmComponent;
class UStaticMeshComponent;

/**
 * Playable pawn for the BlackEntry sample scene.
 * Movement input is driven by ABlackEntryPlayerController (Enhanced Input).
 * This is intentionally minimal: it exists so the sample environment has a
 * controllable camera/player to evaluate the upgraded graphics.
 */
UCLASS()
class BLACKENTRYUE_API ABlackEntryCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	ABlackEntryCharacter();

protected:
	virtual void BeginPlay() override;

	/** Third-person follow camera. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<USpringArmComponent> SpringArm;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UCameraComponent> Camera;

	/** Simple static body so the player is visible without external assets. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Visual", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UStaticMeshComponent> BodyMesh;
};
