// Copyright BLACK ENTRY Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "BlackEntryInteractable.generated.h"

UINTERFACE(MinimalAPI, Blueprintable)
class UBlackEntryInteractable : public UInterface
{
	GENERATED_BODY()
};

/**
 * Interface for world objects the protagonist can examine, toggle, open, or pick up.
 */
class BLACK_ENTRY_API IBlackEntryInteractable
{
	GENERATED_BODY()

public:
	/** Returns the short contextual prompt shown when looking at this object. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "BLACK ENTRY|Interaction")
	FText GetInteractionPrompt() const;

	/** Returns true if the interactor is currently allowed to interact with this object. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "BLACK ENTRY|Interaction")
	bool CanInteract(AActor* Interactor) const;

	/** Executes the interaction from the given actor. Returns true if interaction succeeded. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "BLACK ENTRY|Interaction")
	bool Interact(AActor* Interactor);
};
