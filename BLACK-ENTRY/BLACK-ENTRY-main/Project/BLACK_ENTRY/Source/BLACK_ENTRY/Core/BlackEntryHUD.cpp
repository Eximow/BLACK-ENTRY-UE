// Copyright BLACK ENTRY Studio. All Rights Reserved.

#include "Core/BlackEntryHUD.h"
#include "Player/BlackEntryPlayerCharacter.h"
#include "Player/BlackEntryTacticalWeaponComponent.h"
#include "Player/BlackEntryBodycamModifier.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "GameFramework/PlayerController.h"

void ABlackEntryHUD::DrawHUD()
{
	Super::DrawHUD();

	if (!Canvas)
	{
		return;
	}

	const ABlackEntryPlayerCharacter* PlayerChar = Cast<ABlackEntryPlayerCharacter>(GetOwningPawn());
	if (!PlayerChar)
	{
		return;
	}

	const float CenterX = Canvas->ClipX * 0.5f;
	const float CenterY = Canvas->ClipY * 0.5f;

	// Subtle center interaction dot + prompt only when looking at an interactable
	if (PlayerChar->HasInteractableTarget())
	{
		DrawRect(FLinearColor(0.92f, 0.92f, 0.90f, 0.75f), CenterX - 1.5f, CenterY - 1.5f, 3.0f, 3.0f);

		const FText Prompt = PlayerChar->GetCurrentInteractionPrompt();
		if (!Prompt.IsEmpty() && GEngine && GEngine->GetMediumFont())
		{
			const FString TextStr = FString::Printf(TEXT("[E]  %s"), *Prompt.ToString());
			float TextW = 0.0f;
			float TextH = 0.0f;
			GetTextSize(TextStr, TextW, TextH, GEngine->GetMediumFont(), 1.0f);
			DrawText(TextStr, FLinearColor(0.92f, 0.92f, 0.88f, 0.9f), CenterX - (TextW * 0.5f), CenterY + 34.0f, GEngine->GetMediumFont(), 1.0f, false);
		}
	}

	// Minimal corner tactical camera stamp (low-opacity monochrome, no arcade clutter)
	if (GEngine && GEngine->GetSmallFont())
	{
		FString CamMode = TEXT("CHEST CAM [V]");
		if (const APlayerController* PC = GetOwningPlayerController())
		{
			if (PC->PlayerCameraManager)
			{
				if (const UBlackEntryBodycamModifier* Mod = Cast<UBlackEntryBodycamModifier>(
					PC->PlayerCameraManager->FindCameraModifierByClass(UBlackEntryBodycamModifier::StaticClass())))
				{
					CamMode = (Mod->GetCameraAngle() == EBlackEntryBodycamAngle::ChestRig)
						? TEXT("AXON-CAM // CHEST [V]")
						: TEXT("OPTIC-CAM // EYE [V]");
				}
			}
		}

		DrawRect(FLinearColor(0.85f, 0.14f, 0.14f, 0.72f), 26.0f, 25.0f, 6.0f, 6.0f);
		DrawText(CamMode, FLinearColor(0.82f, 0.84f, 0.82f, 0.55f), 38.0f, 21.0f, GEngine->GetSmallFont(), 1.0f, false);

		if (PlayerChar->GetEquipmentState() == EBlackEntryEquipmentState::TacticalArmed)
		{
			if (const UBlackEntryTacticalWeaponComponent* Weapon = PlayerChar->GetTacticalWeaponComponent())
			{
				const FString StatusStr = Weapon->IsReloading()
					? TEXT("M4A1 // RELOADING")
					: FString::Printf(TEXT("M4A1 // %02d / %02d"), Weapon->GetCurrentAmmo(), Weapon->GetMagazineSize());
				DrawText(StatusStr, FLinearColor(0.82f, 0.84f, 0.82f, 0.58f), 26.0f, Canvas->ClipY - 38.0f, GEngine->GetSmallFont(), 1.0f, false);
			}
		}
	}
}
