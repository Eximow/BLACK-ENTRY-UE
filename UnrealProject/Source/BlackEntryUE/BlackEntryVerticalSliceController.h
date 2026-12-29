// Copyright Epic Games, Inc. All Rights Reserved.
// Adds interaction input to the existing sample controller without replacing it.

#pragma once

#include "CoreMinimal.h"
#include "BlackEntryPlayerController.h"
#include "BlackEntryVerticalSliceController.generated.h"

class UInputAction;

UCLASS()
class BLACKENTRYUE_API ABlackEntryVerticalSliceController : public ABlackEntryPlayerController
{
	GENERATED_BODY()

public:
	ABlackEntryVerticalSliceController();

protected:
	virtual void SetupInputComponent() override;

private:
	UPROPERTY()
	TObjectPtr<UInputAction> InteractAction;

	void OnInteractStarted(const FInputActionValue& Value);
};
