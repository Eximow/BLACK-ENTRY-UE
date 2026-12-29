// Copyright Epic Games, Inc. All Rights Reserved.
// Self-authored vertical-slice player; not the original BLACK ENTRY Content.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "BlackEntryFirstPersonCharacter.generated.h"

class UCameraComponent;
class ABlackEntryInteractiveActor;

/** Ordinary first-person camera with a short interaction trace. No Bodycam. */
UCLASS()
class BLACKENTRYUE_API ABlackEntryFirstPersonCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	ABlackEntryFirstPersonCharacter();

	virtual void Tick(float DeltaTime) override;

	UFUNCTION(BlueprintCallable, Category = "Interaction")
	void TryInteract();

	UFUNCTION(BlueprintPure, Category = "Interaction")
	FText GetInteractionPrompt() const;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UCameraComponent> FirstPersonCamera;

private:
	void UpdateFocus();

	UPROPERTY(Transient)
	TObjectPtr<ABlackEntryInteractiveActor> FocusedInteractable;
};
