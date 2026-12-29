// Copyright Epic Games, Inc. All Rights Reserved.
// Small mission state machine for the self-authored vertical slice.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BlackEntryMissionManager.generated.h"

UENUM(BlueprintType)
enum class EBlackEntryMissionStage : uint8
{
	GoToPersonalOffice = 0,
	AnswerPhone = 1,
	InspectMainOffice = 2,
	Complete = 3
};

UCLASS()
class BLACKENTRYUE_API ABlackEntryMissionManager : public AActor
{
	GENERATED_BODY()

public:
	ABlackEntryMissionManager();

	virtual void BeginPlay() override;

	UFUNCTION(BlueprintCallable, Category = "Mission")
	void NotifyInteraction(FName InteractionId);

	UFUNCTION(BlueprintCallable, Category = "Mission")
	void SaveProgress() const;

	UFUNCTION(BlueprintCallable, Category = "Mission")
	bool LoadProgress();

	UFUNCTION(BlueprintPure, Category = "Mission")
	FText GetObjectiveText() const;

	UFUNCTION(BlueprintPure, Category = "Mission")
	EBlackEntryMissionStage GetMissionStage() const { return MissionStage; }

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mission", meta = (AllowPrivateAccess = "true"))
	EBlackEntryMissionStage MissionStage = EBlackEntryMissionStage::GoToPersonalOffice;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mission", meta = (AllowPrivateAccess = "true"))
	bool bPhoneAnswered = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mission")
	FString SaveSlotName = TEXT("BlackEntryVerticalSlice");
};
