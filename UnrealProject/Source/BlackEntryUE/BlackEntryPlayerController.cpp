// Copyright Epic Games, Inc. All Rights Reserved.
// BlackEntry - Player controller owning the Enhanced Input setup.

#include "BlackEntryPlayerController.h"

#include "EnhancedActionKeyMapping.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputCoreTypes.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "Math/RotationMatrix.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/Character.h"
#include "GameFramework/Pawn.h"

ABlackEntryPlayerController::ABlackEntryPlayerController()
{
	bShowMouseCursor = false;
	bEnableClickEvents = false;
	bEnableMouseOverEvents = false;

	// Input actions are native subobjects, so this first migration stage does
	// not depend on binary IA_*.uasset or IMC_*.uasset files.
	MoveForwardAction = CreateDefaultSubobject<UInputAction>(TEXT("IA_MoveForward"));
	MoveForwardAction->ValueType = EInputActionValueType::Axis1D;

	MoveRightAction = CreateDefaultSubobject<UInputAction>(TEXT("IA_MoveRight"));
	MoveRightAction->ValueType = EInputActionValueType::Axis1D;

	LookAction = CreateDefaultSubobject<UInputAction>(TEXT("IA_Look"));
	LookAction->ValueType = EInputActionValueType::Axis2D;

	JumpAction = CreateDefaultSubobject<UInputAction>(TEXT("IA_Jump"));
	JumpAction->ValueType = EInputActionValueType::Boolean;

	DefaultMappingContext = CreateDefaultSubobject<UInputMappingContext>(TEXT("IMC_BlackEntryDefault"));

	// Forward / back and right / left. Negate is required for the negative keys.
	DefaultMappingContext->MapKey(MoveForwardAction, EKeys::W);
	FEnhancedActionKeyMapping& BackMapping = DefaultMappingContext->MapKey(MoveForwardAction, EKeys::S);
	BackMapping.Modifiers.Add(NewObject<UInputModifierNegate>(DefaultMappingContext.Get()));

	DefaultMappingContext->MapKey(MoveRightAction, EKeys::D);
	FEnhancedActionKeyMapping& LeftMapping = DefaultMappingContext->MapKey(MoveRightAction, EKeys::A);
	LeftMapping.Modifiers.Add(NewObject<UInputModifierNegate>(DefaultMappingContext.Get()));

	DefaultMappingContext->MapKey(LookAction, EKeys::Mouse2D);
	DefaultMappingContext->MapKey(JumpAction, EKeys::SpaceBar);
}

void ABlackEntryPlayerController::BeginPlay()
{
	Super::BeginPlay();

	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	if (DefaultMappingContext && LocalPlayer)
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem =
			ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(LocalPlayer))
		{
			Subsystem->AddMappingContext(DefaultMappingContext, 0);
		}
	}

	SetInputMode(FInputModeGameOnly());
}

void ABlackEntryPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	if (DefaultMappingContext && LocalPlayer)
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem =
			ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(LocalPlayer))
		{
			Subsystem->RemoveMappingContext(DefaultMappingContext);
		}
	}

	Super::EndPlay(EndPlayReason);
}

void ABlackEntryPlayerController::SetupInputComponent()
{
	// The base implementation creates InputComponent using the project's
	// DefaultInputComponentClass (UEnhancedInputComponent in this project).
	Super::SetupInputComponent();

	if (UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(InputComponent))
	{
		EnhancedInput->BindAction(MoveForwardAction, ETriggerEvent::Triggered, this, &ABlackEntryPlayerController::MoveForward);
		EnhancedInput->BindAction(MoveRightAction, ETriggerEvent::Triggered, this, &ABlackEntryPlayerController::MoveRight);
		EnhancedInput->BindAction(LookAction, ETriggerEvent::Triggered, this, &ABlackEntryPlayerController::Look);
		EnhancedInput->BindAction(JumpAction, ETriggerEvent::Started, this, &ABlackEntryPlayerController::OnJumpStarted);
		EnhancedInput->BindAction(JumpAction, ETriggerEvent::Completed, this, &ABlackEntryPlayerController::OnJumpStopped);
	}
}

void ABlackEntryPlayerController::MoveForward(const FInputActionValue& Value)
{
	const float Axis = FMath::Clamp(Value.Get<float>(), -1.f, 1.f);
	APawn* Pawn = GetPawn();
	if (Pawn && !FMath::IsNearlyZero(Axis))
	{
		const FRotator YawRotation(0.f, GetControlRotation().Yaw, 0.f);
		const FVector Direction = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X);
		Pawn->AddMovementInput(Direction, Axis);
	}
}

void ABlackEntryPlayerController::MoveRight(const FInputActionValue& Value)
{
	const float Axis = FMath::Clamp(Value.Get<float>(), -1.f, 1.f);
	APawn* Pawn = GetPawn();
	if (Pawn && !FMath::IsNearlyZero(Axis))
	{
		const FRotator YawRotation(0.f, GetControlRotation().Yaw, 0.f);
		const FVector Direction = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y);
		Pawn->AddMovementInput(Direction, Axis);
	}
}

void ABlackEntryPlayerController::Look(const FInputActionValue& Value)
{
	const FVector2D LookAxis = Value.Get<FVector2D>();
	if (!LookAxis.IsZero())
	{
		// APlayerController exposes AddYawInput/AddPitchInput directly.
		AddYawInput(LookAxis.X * LookSensitivity);
		AddPitchInput(-LookAxis.Y * LookSensitivity);
	}
}

void ABlackEntryPlayerController::OnJumpStarted(const FInputActionValue&)
{
	if (ACharacter* Character = Cast<ACharacter>(GetPawn()))
	{
		Character->Jump();
	}
}

void ABlackEntryPlayerController::OnJumpStopped(const FInputActionValue&)
{
	if (ACharacter* Character = Cast<ACharacter>(GetPawn()))
	{
		Character->StopJumping();
	}
}
