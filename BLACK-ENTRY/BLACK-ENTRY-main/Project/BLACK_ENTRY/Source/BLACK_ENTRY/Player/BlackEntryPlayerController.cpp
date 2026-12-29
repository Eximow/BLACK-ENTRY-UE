// Copyright BLACK ENTRY Studio. All Rights Reserved.

#include "Player/BlackEntryPlayerController.h"
#include "Player/BlackEntryPlayerCharacter.h"
#include "Player/BlackEntryBodycamModifier.h"
#include "Camera/PlayerCameraManager.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "InputCoreTypes.h"

ABlackEntryPlayerController::ABlackEntryPlayerController()
{
}

void ABlackEntryPlayerController::BeginPlay()
{
	Super::BeginPlay();

	if (IsLocalPlayerController())
	{
		if (PlayerCameraManager && !PlayerCameraManager->FindCameraModifierByClass(UBlackEntryBodycamModifier::StaticClass()))
		{
			PlayerCameraManager->AddNewCameraModifier(UBlackEntryBodycamModifier::StaticClass());
		}

		EnsureRuntimeInputContext();
		PushRuntimeActionsToPawn(GetPawn());
	}
}

void ABlackEntryPlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	if (IsLocalPlayerController())
	{
		EnsureRuntimeInputContext();
		PushRuntimeActionsToPawn(InPawn);
	}
}

void ABlackEntryPlayerController::EnsureRuntimeInputContext()
{
	if (!RuntimeFallbackIMC)
	{
		RuntimeFallbackIMC = NewObject<UInputMappingContext>(this, TEXT("IMC_BlackEntryRuntime"));

		auto MakeAction = [this](const TCHAR* Name, EInputActionValueType ValueType) -> UInputAction*
		{
			UInputAction* Action = NewObject<UInputAction>(this, Name);
			Action->ValueType = ValueType;
			return Action;
		};

		RuntimeMoveAction = MakeAction(TEXT("IA_BE_Move"), EInputActionValueType::Axis2D);
		RuntimeLookAction = MakeAction(TEXT("IA_BE_Look"), EInputActionValueType::Axis2D);
		RuntimeJumpAction = MakeAction(TEXT("IA_BE_Jump"), EInputActionValueType::Boolean);
		RuntimeSprintAction = MakeAction(TEXT("IA_BE_Sprint"), EInputActionValueType::Boolean);
		RuntimeCrouchAction = MakeAction(TEXT("IA_BE_Crouch"), EInputActionValueType::Boolean);
		RuntimeSneakAction = MakeAction(TEXT("IA_BE_Sneak"), EInputActionValueType::Boolean);
		RuntimeFlashlightAction = MakeAction(TEXT("IA_BE_Flashlight"), EInputActionValueType::Boolean);
		RuntimeInteractAction = MakeAction(TEXT("IA_BE_Interact"), EInputActionValueType::Boolean);
		RuntimeFireAction = MakeAction(TEXT("IA_BE_Fire"), EInputActionValueType::Boolean);
		RuntimeAimAction = MakeAction(TEXT("IA_BE_Aim"), EInputActionValueType::Boolean);
		RuntimeReloadAction = MakeAction(TEXT("IA_BE_Reload"), EInputActionValueType::Boolean);
		RuntimeToggleCameraAngleAction = MakeAction(TEXT("IA_BE_ToggleCam"), EInputActionValueType::Boolean);
		RuntimeEquipArmedAction = MakeAction(TEXT("IA_BE_EquipArmed"), EInputActionValueType::Boolean);
		RuntimeEquipUnarmedAction = MakeAction(TEXT("IA_BE_EquipUnarmed"), EInputActionValueType::Boolean);

		UInputModifierSwizzleAxis* SwizzleYXZ = NewObject<UInputModifierSwizzleAxis>(this);
		SwizzleYXZ->Order = EInputAxisSwizzle::YXZ;

		UInputModifierNegate* NegateAll = NewObject<UInputModifierNegate>(this);
		UInputModifierNegate* NegateYOnly = NewObject<UInputModifierNegate>(this);
		NegateYOnly->bX = false;
		NegateYOnly->bY = true;
		NegateYOnly->bZ = false;

		{
			FEnhancedActionKeyMapping& W = RuntimeFallbackIMC->MapKey(RuntimeMoveAction, EKeys::W);
			W.Modifiers.Add(SwizzleYXZ);

			FEnhancedActionKeyMapping& S = RuntimeFallbackIMC->MapKey(RuntimeMoveAction, EKeys::S);
			S.Modifiers.Add(SwizzleYXZ);
			S.Modifiers.Add(NegateAll);

			RuntimeFallbackIMC->MapKey(RuntimeMoveAction, EKeys::D);

			FEnhancedActionKeyMapping& A = RuntimeFallbackIMC->MapKey(RuntimeMoveAction, EKeys::A);
			A.Modifiers.Add(NegateAll);
		}

		{
			FEnhancedActionKeyMapping& Look = RuntimeFallbackIMC->MapKey(RuntimeLookAction, EKeys::Mouse2D);
			Look.Modifiers.Add(NegateYOnly);
		}

		RuntimeFallbackIMC->MapKey(RuntimeJumpAction, EKeys::SpaceBar);
		RuntimeFallbackIMC->MapKey(RuntimeSprintAction, EKeys::LeftShift);
		RuntimeFallbackIMC->MapKey(RuntimeCrouchAction, EKeys::C);
		RuntimeFallbackIMC->MapKey(RuntimeCrouchAction, EKeys::LeftControl);
		RuntimeFallbackIMC->MapKey(RuntimeSneakAction, EKeys::LeftAlt);
		RuntimeFallbackIMC->MapKey(RuntimeFlashlightAction, EKeys::F);
		RuntimeFallbackIMC->MapKey(RuntimeInteractAction, EKeys::E);
		RuntimeFallbackIMC->MapKey(RuntimeFireAction, EKeys::LeftMouseButton);
		RuntimeFallbackIMC->MapKey(RuntimeAimAction, EKeys::RightMouseButton);
		RuntimeFallbackIMC->MapKey(RuntimeReloadAction, EKeys::R);
		RuntimeFallbackIMC->MapKey(RuntimeToggleCameraAngleAction, EKeys::V);
		RuntimeFallbackIMC->MapKey(RuntimeEquipArmedAction, EKeys::One);
		RuntimeFallbackIMC->MapKey(RuntimeEquipUnarmedAction, EKeys::Two);
	}

	if (ULocalPlayer* LP = GetLocalPlayer())
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(LP))
		{
			if (!Subsystem->HasMappingContext(RuntimeFallbackIMC))
			{
				Subsystem->AddMappingContext(RuntimeFallbackIMC, 1);
			}
		}
	}
}

void ABlackEntryPlayerController::PushRuntimeActionsToPawn(APawn* InPawn)
{
	if (ABlackEntryPlayerCharacter* PlayerChar = Cast<ABlackEntryPlayerCharacter>(InPawn))
	{
		PlayerChar->SetRuntimeInputActions(
			RuntimeMoveAction,
			RuntimeLookAction,
			RuntimeJumpAction,
			RuntimeSprintAction,
			RuntimeCrouchAction,
			RuntimeSneakAction,
			RuntimeFlashlightAction,
			RuntimeInteractAction,
			RuntimeFireAction,
			RuntimeAimAction,
			RuntimeReloadAction,
			RuntimeToggleCameraAngleAction,
			RuntimeEquipArmedAction,
			RuntimeEquipUnarmedAction);
	}
}
