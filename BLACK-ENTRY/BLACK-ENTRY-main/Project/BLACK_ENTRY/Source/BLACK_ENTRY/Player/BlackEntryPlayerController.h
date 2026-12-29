// Copyright BLACK ENTRY Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "BLACK_ENTRYPlayerController.h"
#include "BlackEntryPlayerController.generated.h"

class UInputAction;
class UInputMappingContext;

/**
 * Primary PlayerController for BLACK ENTRY.
 * Registers Enhanced Input bindings (including runtime fallbacks for movement, interaction,
 * flashlight, M4 rifle controls, and BODYCAM camera angle toggling) and attaches UBlackEntryBodycamModifier.
 */
UCLASS()
class BLACK_ENTRY_API ABlackEntryPlayerController : public ABLACK_ENTRYPlayerController
{
	GENERATED_BODY()

public:
	ABlackEntryPlayerController();

protected:
	virtual void BeginPlay() override;
	virtual void OnPossess(APawn* InPawn) override;

private:
	void EnsureRuntimeInputContext();
	void PushRuntimeActionsToPawn(APawn* InPawn);

	UPROPERTY()
	TObjectPtr<UInputMappingContext> RuntimeFallbackIMC;

	UPROPERTY()
	TObjectPtr<UInputAction> RuntimeMoveAction;

	UPROPERTY()
	TObjectPtr<UInputAction> RuntimeLookAction;

	UPROPERTY()
	TObjectPtr<UInputAction> RuntimeJumpAction;

	UPROPERTY()
	TObjectPtr<UInputAction> RuntimeSprintAction;

	UPROPERTY()
	TObjectPtr<UInputAction> RuntimeCrouchAction;

	UPROPERTY()
	TObjectPtr<UInputAction> RuntimeSneakAction;

	UPROPERTY()
	TObjectPtr<UInputAction> RuntimeFlashlightAction;

	UPROPERTY()
	TObjectPtr<UInputAction> RuntimeInteractAction;

	UPROPERTY()
	TObjectPtr<UInputAction> RuntimeFireAction;

	UPROPERTY()
	TObjectPtr<UInputAction> RuntimeAimAction;

	UPROPERTY()
	TObjectPtr<UInputAction> RuntimeReloadAction;

	UPROPERTY()
	TObjectPtr<UInputAction> RuntimeToggleCameraAngleAction;

	UPROPERTY()
	TObjectPtr<UInputAction> RuntimeEquipArmedAction;

	UPROPERTY()
	TObjectPtr<UInputAction> RuntimeEquipUnarmedAction;
};
