// Copyright BLACK ENTRY Studio. All Rights Reserved.

#include "Core/BlackEntryGameMode.h"
#include "Core/BlackEntryHUD.h"
#include "Player/BlackEntryPlayerCharacter.h"
#include "Player/BlackEntryPlayerController.h"

ABlackEntryGameMode::ABlackEntryGameMode()
{
	DefaultPawnClass = ABlackEntryPlayerCharacter::StaticClass();
	PlayerControllerClass = ABlackEntryPlayerController::StaticClass();
	HUDClass = ABlackEntryHUD::StaticClass();
}
