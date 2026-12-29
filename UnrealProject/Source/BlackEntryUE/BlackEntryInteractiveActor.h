// Copyright Epic Games, Inc. All Rights Reserved.
// Primitive interactive actor used by the self-authored vertical slice.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BlackEntryInteractiveActor.generated.h"

class UStaticMeshComponent;

UCLASS()
class BLACKENTRYUE_API ABlackEntryInteractiveActor : public AActor
{
	GENERATED_BODY()

public:
	ABlackEntryInteractiveActor();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction")
	FText Prompt;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction")
	FName InteractionId = NAME_None;

	FText GetPrompt() const;
	virtual void Interact(AActor* Instigator);

	UStaticMeshComponent* GetMesh() const { return Mesh; }

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Interaction", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UStaticMeshComponent> Mesh;
};
