// Copyright Epic Games, Inc. All Rights Reserved.
// BlackEntry - Sample scene player character (migration skeleton).

#include "BlackEntryCharacter.h"

#include "Camera/CameraComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"

ABlackEntryCharacter::ABlackEntryCharacter()
{
	PrimaryActorTick.bCanEverTick = false;

	// Orient to movement; camera is controlled by mouse look via the controller.
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	if (GetCharacterMovement())
	{
		GetCharacterMovement()->bOrientRotationToMovement = true;
		GetCharacterMovement()->RotationRate = FRotator(0.f, 360.f, 0.f);
		GetCharacterMovement()->MaxWalkSpeed = 600.f;
		GetCharacterMovement()->MinAnalogWalkSpeed = 20.f;
		GetCharacterMovement()->JumpZVelocity = 500.f;
		GetCharacterMovement()->GravityScale = 1.f;
		GetCharacterMovement()->NavAgentProps.bCanCrouch = false;
	}

	SpringArm = CreateDefaultSubobject<USpringArmComponent>(TEXT("SpringArm"));
	SpringArm->SetupAttachment(RootComponent);
	SpringArm->SetRelativeLocation(FVector(0.f, 0.f, 60.f));
	SpringArm->TargetArmLength = 450.f;
	SpringArm->bUsePawnControlRotation = true; // rotate with controller look
	SpringArm->bEnableCameraLag = true;
	SpringArm->CameraLagSpeed = 8.f;
	SpringArm->bDoCollisionTest = true;

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(SpringArm, USpringArmComponent::SocketName);
	Camera->bUsePawnControlRotation = false;
	Camera->FieldOfView = 75.f;

	// ACharacter already owns a skeletal Mesh component; we add a static cube
	// body so the player is visible without any imported asset.
	BodyMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BodyMesh"));
	BodyMesh->SetupAttachment(GetCapsuleComponent());
	BodyMesh->SetMobility(EComponentMobility::Movable);
	BodyMesh->SetRelativeLocation(FVector(0.f, 0.f, -90.f));
	BodyMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeMesh.Succeeded())
	{
		BodyMesh->SetStaticMesh(CubeMesh.Object);
		BodyMesh->SetRelativeScale3D(FVector(1.5f, 1.5f, 3.f));
	}
}

void ABlackEntryCharacter::BeginPlay()
{
	Super::BeginPlay();
}
