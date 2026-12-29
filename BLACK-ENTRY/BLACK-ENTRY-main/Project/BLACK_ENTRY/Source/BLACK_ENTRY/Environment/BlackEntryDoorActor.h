// Copyright BLACK ENTRY Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Interaction/BlackEntryInteractable.h"
#include "BlackEntryDoorActor.generated.h"

class USceneComponent;
class UStaticMeshComponent;

/**
 * Interactive hinged door actor supporting smooth opening/closing and locked feedback.
 */
UCLASS()
class BLACK_ENTRY_API ABlackEntryDoorActor : public AActor, public IBlackEntryInteractable
{
	GENERATED_BODY()

public:
	ABlackEntryDoorActor();

	virtual FText GetInteractionPrompt_Implementation() const override;
	virtual bool CanInteract_Implementation(AActor* Interactor) const override;
	virtual bool Interact_Implementation(AActor* Interactor) override;

	UFUNCTION(BlueprintCallable, Category = "BLACK ENTRY|Door")
	void SetLocked(bool bNewLocked) { bLocked = bNewLocked; }

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> HingePivot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> DoorMesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door")
	bool bIsOpen = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door")
	bool bLocked = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door", meta = (ClampMin = 15.0f, ClampMax = 140.0f))
	float OpenAngle = 92.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door", meta = (ClampMin = 1.0f, ClampMax = 15.0f))
	float SwingSpeed = 4.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door")
	FText OpenPrompt = NSLOCTEXT("BlackEntry", "OpenDoor", "Open Door");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door")
	FText ClosePrompt = NSLOCTEXT("BlackEntry", "CloseDoor", "Close Door");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door")
	FText LockedPrompt = NSLOCTEXT("BlackEntry", "LockedDoor", "Locked");

private:
	float CurrentYaw = 0.0f;
	float RattleTime = 0.0f;
};
