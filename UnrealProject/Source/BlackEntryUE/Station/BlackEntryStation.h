// Copyright Epic Games, Inc. All Rights Reserved.
// Runtime greybox station; not an authored .umap or production environment.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BlackEntryStation.generated.h"

class UStaticMesh;
class UStaticMeshComponent;
class ABlackEntryInteractiveActor;

UCLASS()
class BLACKENTRYUE_API ABlackEntryStation : public AActor
{
	GENERATED_BODY()

public:
	ABlackEntryStation();

	virtual void BeginPlay() override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Blockout")
	FVector PlayerSpawnLocation = FVector(-16000.f, -1500.f, 250.f);

private:
	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> CubeMesh;

	bool bBuilt = false;

	UStaticMeshComponent* AddBox(const FString& Name, const FVector& Location, const FVector& Size);
	void AddRoom(const FString& Name, const FVector& Center, const FVector& Size);
	void AddRoomLight(const FString& Name, const FVector& Location);
	ABlackEntryInteractiveActor* AddInteractiveProp(const FString& Name, const FVector& Location,
		const FVector& Size, const FText& Prompt, FName InteractionId);
};
