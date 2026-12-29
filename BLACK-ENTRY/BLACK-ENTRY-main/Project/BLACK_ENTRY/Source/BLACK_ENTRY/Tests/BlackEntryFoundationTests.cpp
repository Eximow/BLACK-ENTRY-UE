// Copyright BLACK ENTRY Studio. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "Player/BlackEntryPlayerCharacter.h"
#include "Player/BlackEntryFlashlightComponent.h"
#include "Player/BlackEntryTacticalWeaponComponent.h"
#include "Player/BlackEntryBodycamModifier.h"
#include "Environment/BlackEntryDoorActor.h"
#include "Core/BlackEntryGameMode.h"
#include "Engine/World.h"
#include "UObject/Script.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FBlackEntryPlayerDefaultsTest,
	"BLACK_ENTRY.Player.DefaultsAndFlashlight",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBlackEntryPlayerDefaultsTest::RunTest(const FString& Parameters)
{
	const ABlackEntryPlayerCharacter* DefaultChar = GetDefault<ABlackEntryPlayerCharacter>();
	TestNotNull(TEXT("Default ABlackEntryPlayerCharacter exists"), DefaultChar);
	TestNotNull(TEXT("FlashlightComponent exists on CDO"), DefaultChar->GetFlashlightComponent());
	TestNotNull(TEXT("TacticalWeaponComponent exists on CDO"), DefaultChar->GetTacticalWeaponComponent());
	TestEqual(TEXT("Default stamina is 100%"), DefaultChar->GetStaminaPercent(), 1.0f);
	TestEqual(TEXT("Default state starts TacticalArmed"), DefaultChar->GetEquipmentState(), EBlackEntryEquipmentState::TacticalArmed);

	const ABlackEntryGameMode* DefaultGM = GetDefault<ABlackEntryGameMode>();
	TestNotNull(TEXT("Default ABlackEntryGameMode exists"), DefaultGM);
	TestEqual(TEXT("GameMode uses ABlackEntryPlayerCharacter"), DefaultGM->DefaultPawnClass.Get(), ABlackEntryPlayerCharacter::StaticClass());

	UBlackEntryFlashlightComponent* TestLight = NewObject<UBlackEntryFlashlightComponent>();
	TestTrue(TEXT("Flashlight starts enabled"), TestLight->IsFlashlightOn());
	TestLight->ToggleFlashlight();
	TestFalse(TEXT("Flashlight toggles off"), TestLight->IsFlashlightOn());
	TestLight->ToggleFlashlight();
	TestTrue(TEXT("Flashlight toggles back on"), TestLight->IsFlashlightOn());

	UBlackEntryBodycamModifier* TestMod = NewObject<UBlackEntryBodycamModifier>();
	TestEqual(TEXT("Bodycam defaults to ChestRig"), TestMod->GetCameraAngle(), EBlackEntryBodycamAngle::ChestRig);
	TestMod->ToggleCameraAngle();
	TestEqual(TEXT("Bodycam toggles to HelmetEye"), TestMod->GetCameraAngle(), EBlackEntryBodycamAngle::HelmetEye);

	UBlackEntryTacticalWeaponComponent* TestWeapon = NewObject<UBlackEntryTacticalWeaponComponent>();
	TestEqual(TEXT("M4 defaults to 30 rounds"), TestWeapon->GetCurrentAmmo(), 30);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FBlackEntryDoorInteractionTest,
	"BLACK_ENTRY.Environment.DoorInteraction",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBlackEntryDoorInteractionTest::RunTest(const FString& Parameters)
{
	FEditorScriptExecutionGuard ScriptGuard;

	UWorld* TestWorld = UWorld::CreateWorld(EWorldType::Game, false);
	TestNotNull(TEXT("Transient test world created"), TestWorld);
	if (!TestWorld)
	{
		return false;
	}

	ABlackEntryDoorActor* Door = TestWorld->SpawnActor<ABlackEntryDoorActor>();
	TestNotNull(TEXT("Door spawned in test world"), Door);

	if (Door)
	{
		TestTrue(TEXT("Door implements IBlackEntryInteractable"), Door->GetClass()->ImplementsInterface(UBlackEntryInteractable::StaticClass()));
		TestTrue(TEXT("Unlocked door opens on Interact"), IBlackEntryInteractable::Execute_Interact(Door, Door));

		Door->SetLocked(true);
		TestFalse(TEXT("Locked door refuses open on Interact"), IBlackEntryInteractable::Execute_Interact(Door, Door));
	}

	TestWorld->DestroyWorld(false);
	return true;
}
