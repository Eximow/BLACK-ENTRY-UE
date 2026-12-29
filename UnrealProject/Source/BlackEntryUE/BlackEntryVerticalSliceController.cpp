// Copyright Epic Games, Inc. All Rights Reserved.

#include "BlackEntryVerticalSliceController.h"

#include "BlackEntryFirstPersonCharacter.h"
#include "EnhancedInputComponent.h"
#include "InputAction.h"
#include "InputCoreTypes.h"
#include "InputMappingContext.h"

ABlackEntryVerticalSliceController::ABlackEntryVerticalSliceController()
{
	InteractAction = CreateDefaultSubobject<UInputAction>(TEXT("IA_Interact"));
	InteractAction->ValueType = EInputActionValueType::Boolean;
	if (DefaultMappingContext)
	{
		DefaultMappingContext->MapKey(InteractAction, EKeys::E);
	}
}

void ABlackEntryVerticalSliceController::SetupInputComponent()
{
	Super::SetupInputComponent();
	if (UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(InputComponent))
	{
		EnhancedInput->BindAction(InteractAction, ETriggerEvent::Started, this, &ABlackEntryVerticalSliceController::OnInteractStarted);
	}
}

void ABlackEntryVerticalSliceController::OnInteractStarted(const FInputActionValue&)
{
	if (ABlackEntryFirstPersonCharacter* Player = Cast<ABlackEntryFirstPersonCharacter>(GetPawn()))
	{
		Player->TryInteract();
	}
}
