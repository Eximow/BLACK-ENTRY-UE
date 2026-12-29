// Copyright Epic Games, Inc. All Rights Reserved.

#include "BlackEntryMissionManager.h"

#include "BlackEntrySaveGame.h"
#include "Kismet/GameplayStatics.h"

ABlackEntryMissionManager::ABlackEntryMissionManager()
{
	PrimaryActorTick.bCanEverTick = false;
}

void ABlackEntryMissionManager::BeginPlay()
{
	Super::BeginPlay();
	LoadProgress();
}

void ABlackEntryMissionManager::NotifyInteraction(FName InteractionId)
{
	if (InteractionId == FName(TEXT("Phone")) &&
		(MissionStage == EBlackEntryMissionStage::GoToPersonalOffice || MissionStage == EBlackEntryMissionStage::AnswerPhone))
	{
		bPhoneAnswered = true;
		MissionStage = EBlackEntryMissionStage::InspectMainOffice;
		SaveProgress();
	}
	else if (InteractionId == FName(TEXT("MainOfficeConsole")) && MissionStage == EBlackEntryMissionStage::InspectMainOffice)
	{
		MissionStage = EBlackEntryMissionStage::Complete;
		SaveProgress();
	}
}

FText ABlackEntryMissionManager::GetObjectiveText() const
{
	switch (MissionStage)
	{
	case EBlackEntryMissionStage::GoToPersonalOffice:
	case EBlackEntryMissionStage::AnswerPhone:
		return NSLOCTEXT("BlackEntry", "ObjectivePhone", "Go to the personal office and answer the telephone [E].");
	case EBlackEntryMissionStage::InspectMainOffice:
		return NSLOCTEXT("BlackEntry", "ObjectiveConsole", "Inspect the main-office console [E].");
	case EBlackEntryMissionStage::Complete:
		return NSLOCTEXT("BlackEntry", "ObjectiveComplete", "Vertical slice complete. Original Content migration remains pending.");
	default:
		return FText::GetEmpty();
	}
}

void ABlackEntryMissionManager::SaveProgress() const
{
	UBlackEntrySaveGame* SaveGame = Cast<UBlackEntrySaveGame>(
		UGameplayStatics::CreateSaveGameObject(UBlackEntrySaveGame::StaticClass()));
	if (!SaveGame)
	{
		return;
	}

	SaveGame->Version = 1;
	SaveGame->MissionStage = static_cast<int32>(MissionStage);
	SaveGame->bPhoneAnswered = bPhoneAnswered;
	UGameplayStatics::SaveGameToSlot(SaveGame, SaveSlotName, 0);
}

bool ABlackEntryMissionManager::LoadProgress()
{
	if (!UGameplayStatics::DoesSaveGameExist(SaveSlotName, 0))
	{
		return false;
	}

	UBlackEntrySaveGame* SaveGame = Cast<UBlackEntrySaveGame>(
		UGameplayStatics::LoadGameFromSlot(SaveSlotName, 0));
	if (!SaveGame || SaveGame->Version != 1 ||
		SaveGame->MissionStage < 0 || SaveGame->MissionStage > static_cast<int32>(EBlackEntryMissionStage::Complete))
	{
		return false;
	}

	MissionStage = static_cast<EBlackEntryMissionStage>(SaveGame->MissionStage);
	bPhoneAnswered = SaveGame->bPhoneAnswered;
	return true;
}
