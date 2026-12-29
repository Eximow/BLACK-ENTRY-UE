// Copyright Epic Games, Inc. All Rights Reserved.
// BlackEntry - Player controller owning the Enhanced Input setup.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "InputActionValue.h"
#include "BlackEntryPlayerController.generated.h"

class UInputAction;
class UInputMappingContext;

/**
 * Owns the Enhanced Input actions and mapping context so the sample scene is
 * playable without externally-authored .uasset input assets.
 *
 * The project selects UEnhancedInputComponent in DefaultInput.ini. Calling the
 * base SetupInputComponent() creates that component and then this controller
 * binds the actions to the currently possessed pawn.
 */
UCLASS()
class BLACKENTRYUE_API ABlackEntryPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	ABlackEntryPlayerController();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void SetupInputComponent() override;

	// Input callbacks
	void MoveForward(const FInputActionValue& Value);
	void MoveRight(const FInputActionValue& Value);
	void Look(const FInputActionValue& Value);
	void OnJumpStarted(const FInputActionValue& Value);
	void OnJumpStopped(const FInputActionValue& Value);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputMappingContext> DefaultMappingContext;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> MoveForwardAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> MoveRightAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> LookAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> JumpAction;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input", meta = (ClampMin = "0.0"))
	float LookSensitivity = 1.0f;
};
