// Copyright BLACK ENTRY Studio. All Rights Reserved.

#include "Player/BlackEntryPlayerCharacter.h"
#include "Player/BlackEntryFlashlightComponent.h"
#include "Player/BlackEntryTacticalWeaponComponent.h"
#include "Player/BlackEntryBodycamModifier.h"
#include "Interaction/BlackEntryInteractable.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Animation/AnimSequence.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"
#include "EnhancedInputComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "BLACK_ENTRY.h"

ABlackEntryPlayerCharacter::ABlackEntryPlayerCharacter()
{
	PrimaryActorTick.bCanEverTick = true;

	UCharacterMovementComponent* MoveComp = GetCharacterMovement();
	MoveComp->GetNavAgentPropertiesRef().bCanCrouch = true;
	MoveComp->SetCrouchedHalfHeight(58.0f);
	MoveComp->MaxWalkSpeed = WalkSpeed;
	MoveComp->MaxWalkSpeedCrouched = CrouchSpeed;
	MoveComp->MaxAcceleration = 1350.0f;
	MoveComp->BrakingDecelerationWalking = 1100.0f;
	MoveComp->GroundFriction = 6.5f;

	CrouchedEyeHeight = 46.0f;

	// Detach FP camera cleanly onto RootComponent so crouch/pitch never fights AnimBP blueprint casts
	if (GetFirstPersonCameraComponent())
	{
		GetFirstPersonCameraComponent()->SetupAttachment(GetRootComponent());
		GetFirstPersonCameraComponent()->SetRelativeLocationAndRotation(FVector(0.0f, 0.0f, BaseEyeHeight), FRotator::ZeroRotator);
		GetFirstPersonCameraComponent()->bUsePawnControlRotation = true;
		GetFirstPersonCameraComponent()->FirstPersonFieldOfView = 105.0f;
		GetFirstPersonCameraComponent()->FirstPersonScale = 0.65f;
	}

	// Arm pivot sweeps both SWAT arms + AR-15 together inside BODYCAM free-aim deadzone
	FirstPersonArmPivot = CreateDefaultSubobject<USceneComponent>(TEXT("FirstPersonArmPivot"));
	if (GetFirstPersonCameraComponent())
	{
		FirstPersonArmPivot->SetupAttachment(GetFirstPersonCameraComponent());
	}
	else
	{
		FirstPersonArmPivot->SetupAttachment(GetRootComponent());
	}

	// Viewmodel light: keeps the held rifle and the gloved hands readable in dark environments.
	// It only affects lighting channel 1, which the first-person arms and weapon additionally accept.
	ViewModelLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("ViewModelLight"));
	ViewModelLight->SetupAttachment(FirstPersonArmPivot);
	ViewModelLight->SetRelativeLocation(FVector(12.0f, 6.0f, 16.0f));
	ViewModelLight->SetIntensityUnits(ELightUnits::Lumens);
	// 6 lumens left the rifle reading as a dark silhouette in the night level (only a thin edge
	// highlight and the optic glint survived). This light is on lighting channel 1 only, so it
	// touches the first-person arms and weapon and nothing in the environment.
	ViewModelLight->Intensity = 30.0f;
	ViewModelLight->AttenuationRadius = 240.0f;
	ViewModelLight->CastShadows = false;
	ViewModelLight->SetLightColor(FLinearColor(1.0f, 0.96f, 0.90f));
	ViewModelLight->SetLightingChannels(false, true, false);

	// Third-person shadow fallback body + dedicated anatomical CC0 SWAT first-person arms & gloved hands
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> MannyMesh(
		TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple"));
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> SwatArmsMesh(
		TEXT("/Game/BLACK_ENTRY/Characters/SK_SWAT_Arms.SK_SWAT_Arms"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> SwatSkinMat(
		TEXT("/Game/BLACK_ENTRY/Materials/MI_SWAT_Skin.MI_SWAT_Skin"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> SwatSleevesMat(
		TEXT("/Game/BLACK_ENTRY/Materials/MI_SWAT_Sleeves.MI_SWAT_Sleeves"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> SwatGlovesMat(
		TEXT("/Game/BLACK_ENTRY/Materials/MI_SWAT_Gloves.MI_SWAT_Gloves"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> IdleAnim(
		TEXT("/Game/BLACK_ENTRY/Characters/Anims/Anim_SWAT_Idle.Anim_SWAT_Idle"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> WalkAnim(
		TEXT("/Game/BLACK_ENTRY/Characters/Anims/Anim_SWAT_Walk.Anim_SWAT_Walk"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> AdsAnim(
		TEXT("/Game/BLACK_ENTRY/Characters/Anims/Anim_SWAT_ADS.Anim_SWAT_ADS"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> FireAnim(
		TEXT("/Game/BLACK_ENTRY/Characters/Anims/Anim_SWAT_Fire.Anim_SWAT_Fire"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> ReloadAnim(
		TEXT("/Game/BLACK_ENTRY/Characters/Anims/Anim_SWAT_Reload.Anim_SWAT_Reload"));

	if (IdleAnim.Succeeded()) { RifleIdleAnim = IdleAnim.Object; }
	if (WalkAnim.Succeeded()) { RifleWalkAnim = WalkAnim.Object; }
	if (AdsAnim.Succeeded()) { RifleADSAnim = AdsAnim.Object; }
	if (FireAnim.Succeeded()) { RifleFireAnim = FireAnim.Object; }
	if (ReloadAnim.Succeeded()) { RifleReloadAnim = ReloadAnim.Object; }

	if (GetMesh() && MannyMesh.Succeeded())
	{
		GetMesh()->SetSkeletalMeshAsset(MannyMesh.Object);
		GetMesh()->SetRelativeLocationAndRotation(FVector(-10.0f, 0.0f, -96.0f), FRotator(0.0f, -90.0f, 0.0f));
	}

	if (GetFirstPersonMesh())
	{
		GetFirstPersonMesh()->SetupAttachment(FirstPersonArmPivot);
		// Frame both Crye rolled sleeves, forearm, gloved pistol-grip & C-clamp hands inside wide chestcam view
		GetFirstPersonMesh()->SetRelativeLocationAndRotation(FVector(-1.5f, -3.5f, -136.5f), FRotator(3.5f, -91.5f, 0.0f));
		if (SwatArmsMesh.Succeeded())
		{
			GetFirstPersonMesh()->SetSkeletalMeshAsset(SwatArmsMesh.Object);
		}
		else if (MannyMesh.Succeeded())
		{
			GetFirstPersonMesh()->SetSkeletalMeshAsset(MannyMesh.Object);
		}
		GetFirstPersonMesh()->SetAnimationMode(EAnimationMode::AnimationSingleNode);
		if (SwatSkinMat.Succeeded())
		{
			GetFirstPersonMesh()->SetMaterial(0, SwatSkinMat.Object);
		}
		if (SwatSleevesMat.Succeeded())
		{
			GetFirstPersonMesh()->SetMaterial(1, SwatSleevesMat.Object);
		}
		if (SwatGlovesMat.Succeeded())
		{
			GetFirstPersonMesh()->SetMaterial(2, SwatGlovesMat.Object);
		}
	}

	// Attach weapon directly onto authored HandGrip_R socket bone (1:1 grip alignment with both hands)
	TacticalWeaponComponent = CreateDefaultSubobject<UBlackEntryTacticalWeaponComponent>(TEXT("TacticalWeaponComponent"));
	TacticalWeaponComponent->SetupAttachment(GetFirstPersonMesh(), FName("HandGrip_R"));

	// Rail-mounted flashlight follows weapon barrel & hands inside free-aim deadzone
	FlashlightComponent = CreateDefaultSubobject<UBlackEntryFlashlightComponent>(TEXT("FlashlightComponent"));
	FlashlightComponent->SetupAttachment(TacticalWeaponComponent);
	FlashlightComponent->SetRelativeLocationAndRotation(FVector(0.0f, 52.0f, 6.8f), FRotator(0.0f, 90.0f, 0.0f));
}

void ABlackEntryPlayerCharacter::BeginPlay()
{
	Super::BeginPlay();

	bUsingCapsuleCameraFallback = true;
	CurrentStamina = MaxStamina;
	CurrentCameraEyeZ = BaseEyeHeight;
	UpdateMovementSpeed();

	if (GetFirstPersonMesh())
	{
		if (RifleIdleAnim)
		{
			GetFirstPersonMesh()->PlayAnimation(RifleIdleAnim, true);
			GetFirstPersonMesh()->TickAnimation(0.016f, false);
			GetFirstPersonMesh()->RefreshBoneTransforms();
		}

		// Accept the dedicated viewmodel light on top of normal world lighting.
		GetFirstPersonMesh()->SetLightingChannels(true, true, false);

		// Derive the authored attachment pose from the live rig: socket-scale compensation plus the bore
		// axis taken from where the player is actually aiming, so the barrel follows the view.
		if (TacticalWeaponComponent)
		{
			const FVector AimForward = GetFirstPersonCameraComponent()
				? GetFirstPersonCameraComponent()->GetForwardVector()
				: GetActorForwardVector();
			const FVector AimUp = GetFirstPersonCameraComponent()
				? GetFirstPersonCameraComponent()->GetUpVector()
				: GetActorUpVector();
			TacticalWeaponComponent->BuildWeaponRig(AimForward, AimUp);

			const FTransform RightGripWorld = GetFirstPersonMesh()->GetSocketTransform(FName("HandGrip_R"), RTS_World);
			const FTransform LeftWristWorld = GetFirstPersonMesh()->GetSocketTransform(FName("wrist_L"), RTS_World);
			FTransform UnscaledGrip = RightGripWorld;
			UnscaledGrip.SetScale3D(FVector::OneVector);
			const FVector RelLeftWrist = UnscaledGrip.InverseTransformPosition(LeftWristWorld.GetLocation());
			const FVector MuzzleWorld = TacticalWeaponComponent->GetMuzzleWorldLocation();
			UE_LOG(LogBLACK_ENTRY, Log,
				TEXT("Weapon rig built: gripScale=(%.1f, %.1f, %.1f) supportHandLocal=(%.2f, %.2f, %.2f) cm muzzle=(%.1f, %.1f, %.1f)"),
				RightGripWorld.GetScale3D().X, RightGripWorld.GetScale3D().Y, RightGripWorld.GetScale3D().Z,
				RelLeftWrist.X, RelLeftWrist.Y, RelLeftWrist.Z,
				MuzzleWorld.X, MuzzleWorld.Y, MuzzleWorld.Z);
		}
	}

	SetEquipmentState(EquipmentState);
}

void ABlackEntryPlayerCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	UpdateStamina(DeltaTime);
	UpdateMovementSpeed();
	if (bUsingCapsuleCameraFallback && GetFirstPersonCameraComponent())
	{
		const float TargetZ = bIsCrouched ? CrouchedEyeHeight : BaseEyeHeight;
		CurrentCameraEyeZ = FMath::FInterpTo(CurrentCameraEyeZ, TargetZ, DeltaTime, 10.0f);
		GetFirstPersonCameraComponent()->SetRelativeLocation(FVector(0.0f, 0.0f, CurrentCameraEyeZ));
	}

	// One gait clock per frame. Camera, weapon and footstep events all read StrideState, so they cannot drift.
	UpdateLocomotionState(DeltaTime);

	UBlackEntryBodycamModifier* BodycamModifier = nullptr;
	if (const APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (PC->PlayerCameraManager)
		{
			BodycamModifier = Cast<UBlackEntryBodycamModifier>(
				PC->PlayerCameraManager->FindCameraModifierByClass(UBlackEntryBodycamModifier::StaticClass()));
		}
	}

	if (BodycamModifier)
	{
		BodycamModifier->UpdateStrideState(StrideState);
	}

	if (TacticalWeaponComponent)
	{
		TacticalWeaponComponent->UpdateWeaponPose(DeltaTime, StrideState);
	}

	// Drive FirstPersonArmPivot with smooth Reissad BODYCAM Free-Aim deadzone & sprint/ADS framing
	const bool bAimingNow = (EquipmentState == EBlackEntryEquipmentState::TacticalArmed) && TacticalWeaponComponent && TacticalWeaponComponent->IsAiming();
	if (FirstPersonArmPivot)
	{
		DeadzoneYaw = FMath::FInterpTo(DeadzoneYaw, 0.0f, DeltaTime, bAimingNow ? 9.0f : 3.2f);
		DeadzonePitch = FMath::FInterpTo(DeadzonePitch, 0.0f, DeltaTime, bAimingNow ? 9.0f : 3.2f);
		const float SprintPitch = bIsSprinting ? -5.5f : 0.0f;
		const float SprintYaw = bIsSprinting ? 7.0f : 0.0f;
		const FRotator TargetPivotRot(
			FMath::Clamp(-DeadzonePitch, -6.0f, 6.0f) + (bAimingNow ? 2.2f : SprintPitch),
			FMath::Clamp(DeadzoneYaw, -8.5f, 8.5f) + SprintYaw,
			bAimingNow ? -8.0f : 0.0f);
		FirstPersonArmPivot->SetRelativeRotation(FMath::RInterpTo(FirstPersonArmPivot->GetRelativeRotation(), TargetPivotRot, DeltaTime, 12.0f));
	}

	// Switch cleanly between SWAT Idle / Walk / ADS AnimSequences (hands stay locked 1:1 on AR-15)
	if (EquipmentState == EBlackEntryEquipmentState::TacticalArmed && GetFirstPersonMesh())
	{
		if (ActionAnimHoldRemaining > 0.0f)
		{
			ActionAnimHoldRemaining = FMath::Max(0.0f, ActionAnimHoldRemaining - DeltaTime);
			if (ActionAnimHoldRemaining <= 0.0f)
			{
				bPlayingWalkAnim = false;
				bPlayingADSAnim = false;
				if (bAimingNow && RifleADSAnim)
				{
					bPlayingADSAnim = true;
					GetFirstPersonMesh()->PlayAnimation(RifleADSAnim, false);
				}
				else if (RifleIdleAnim)
				{
					GetFirstPersonMesh()->PlayAnimation(RifleIdleAnim, true);
				}
			}
		}
		else if (bAimingNow && RifleADSAnim)
		{
			if (!bPlayingADSAnim)
			{
				bPlayingADSAnim = true;
				bPlayingWalkAnim = false;
				GetFirstPersonMesh()->PlayAnimation(RifleADSAnim, false);
			}
		}
		else
		{
			if (bPlayingADSAnim)
			{
				bPlayingADSAnim = false;
				bPlayingWalkAnim = false;
				if (RifleIdleAnim)
				{
					GetFirstPersonMesh()->PlayAnimation(RifleIdleAnim, true);
				}
			}
			const bool bMovingNow = StrideState.NormalizedSpeed > 0.28f;
			if (bMovingNow && !bPlayingWalkAnim && RifleWalkAnim)
			{
				bPlayingWalkAnim = true;
				GetFirstPersonMesh()->PlayAnimation(RifleWalkAnim, true);
			}
			else if (!bMovingNow && bPlayingWalkAnim && RifleIdleAnim)
			{
				bPlayingWalkAnim = false;
				GetFirstPersonMesh()->PlayAnimation(RifleIdleAnim, true);
			}
		}
	}

	UpdateFlashlightPlacement(DeltaTime);
	UpdateInteractionTrace();
}

void ABlackEntryPlayerCharacter::DoAim(float Yaw, float Pitch)
{
	// Reissad Studio BODYCAM Free-Aim Deadzone:
	// First sweep weapon & hands gently inside deadzone before body/camera turns full speed
	const bool bAimingNow = (EquipmentState == EBlackEntryEquipmentState::TacticalArmed) && TacticalWeaponComponent && TacticalWeaponComponent->IsAiming();
	const float MaxDzYaw = bAimingNow ? 2.5f : 7.5f;
	const float MaxDzPitch = bAimingNow ? 1.8f : 5.0f;

	float PassYaw = Yaw;
	float PassPitch = Pitch;
	const float PrevYaw = DeadzoneYaw;
	const float PrevPitch = DeadzonePitch;
	DeadzoneYaw = FMath::Clamp(DeadzoneYaw + Yaw * 0.65f, -MaxDzYaw, MaxDzYaw);
	DeadzonePitch = FMath::Clamp(DeadzonePitch + Pitch * 0.65f, -MaxDzPitch, MaxDzPitch);

	// Inside deadzone blend 45% turn to camera + full overflow beyond deadzone edge
	if (FMath::Abs(PrevYaw + Yaw * 0.65f) <= MaxDzYaw)
	{
		PassYaw = Yaw * (bAimingNow ? 0.72f : 0.45f);
	}
	if (FMath::Abs(PrevPitch + Pitch * 0.65f) <= MaxDzPitch)
	{
		PassPitch = Pitch * (bAimingNow ? 0.72f : 0.45f);
	}

	Super::DoAim(PassYaw, PassPitch);
}

void ABlackEntryPlayerCharacter::Landed(const FHitResult& Hit)
{
	const float ImpactSpeed = GetVelocity().Z;
	Super::Landed(Hit);

	if (const APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (PC->PlayerCameraManager)
		{
			if (UBlackEntryBodycamModifier* Mod = Cast<UBlackEntryBodycamModifier>(
				PC->PlayerCameraManager->FindCameraModifierByClass(UBlackEntryBodycamModifier::StaticClass())))
			{
				Mod->NotifyLanded(ImpactSpeed);
			}
		}
	}
}

void ABlackEntryPlayerCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	if (UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(PlayerInputComponent))
	{
		BindExtraInputActions(EnhancedInput);
	}
}

void ABlackEntryPlayerCharacter::SetRuntimeInputActions(
	UInputAction* InMove,
	UInputAction* InLook,
	UInputAction* InJump,
	UInputAction* InSprint,
	UInputAction* InCrouch,
	UInputAction* InSneak,
	UInputAction* InFlashlight,
	UInputAction* InInteract,
	UInputAction* InFire,
	UInputAction* InAim,
	UInputAction* InReload,
	UInputAction* InToggleCameraAngle,
	UInputAction* InEquipArmed,
	UInputAction* InEquipUnarmed)
{
	if (!MoveAction && InMove) { MoveAction = InMove; }
	if (!LookAction && InLook) { LookAction = InLook; }
	if (!JumpAction && InJump) { JumpAction = InJump; }
	if (!SprintAction && InSprint) { SprintAction = InSprint; }
	if (!CrouchAction && InCrouch) { CrouchAction = InCrouch; }
	if (!SneakAction && InSneak) { SneakAction = InSneak; }
	if (!FlashlightAction && InFlashlight) { FlashlightAction = InFlashlight; }
	if (!InteractAction && InInteract) { InteractAction = InInteract; }
	if (!FireAction && InFire) { FireAction = InFire; }
	if (!AimAction && InAim) { AimAction = InAim; }
	if (!ReloadAction && InReload) { ReloadAction = InReload; }
	if (!ToggleCameraAngleAction && InToggleCameraAngle) { ToggleCameraAngleAction = InToggleCameraAngle; }
	if (!EquipArmedAction && InEquipArmed) { EquipArmedAction = InEquipArmed; }
	if (!EquipUnarmedAction && InEquipUnarmed) { EquipUnarmedAction = InEquipUnarmed; }

	if (UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(InputComponent))
	{
		if (!bBoundFallbackBaseActions)
		{
			if (InMove && MoveAction == InMove)
			{
				EnhancedInput->BindAction(MoveAction, ETriggerEvent::Triggered, this, &ABlackEntryPlayerCharacter::MoveInput);
			}
			if (InLook && LookAction == InLook)
			{
				EnhancedInput->BindAction(LookAction, ETriggerEvent::Triggered, this, &ABlackEntryPlayerCharacter::LookInput);
			}
			if (InJump && JumpAction == InJump)
			{
				EnhancedInput->BindAction(JumpAction, ETriggerEvent::Started, this, &ABlackEntryPlayerCharacter::DoJumpStart);
				EnhancedInput->BindAction(JumpAction, ETriggerEvent::Completed, this, &ABlackEntryPlayerCharacter::DoJumpEnd);
			}
			bBoundFallbackBaseActions = true;
		}
		BindExtraInputActions(EnhancedInput);
	}
}

void ABlackEntryPlayerCharacter::BindExtraInputActions(UEnhancedInputComponent* EnhancedInput)
{
	if (!EnhancedInput || bBoundExtraActions)
	{
		return;
	}

	bool bBoundAny = false;
	if (SprintAction)
	{
		EnhancedInput->BindAction(SprintAction, ETriggerEvent::Started, this, &ABlackEntryPlayerCharacter::StartSprint);
		EnhancedInput->BindAction(SprintAction, ETriggerEvent::Completed, this, &ABlackEntryPlayerCharacter::StopSprint);
		bBoundAny = true;
	}
	if (CrouchAction)
	{
		EnhancedInput->BindAction(CrouchAction, ETriggerEvent::Started, this, &ABlackEntryPlayerCharacter::ToggleCrouchState);
		bBoundAny = true;
	}
	if (SneakAction)
	{
		EnhancedInput->BindAction(SneakAction, ETriggerEvent::Started, this, &ABlackEntryPlayerCharacter::StartSneak);
		EnhancedInput->BindAction(SneakAction, ETriggerEvent::Completed, this, &ABlackEntryPlayerCharacter::StopSneak);
		bBoundAny = true;
	}
	if (FlashlightAction)
	{
		EnhancedInput->BindAction(FlashlightAction, ETriggerEvent::Started, this, &ABlackEntryPlayerCharacter::ToggleFlashlight);
		bBoundAny = true;
	}
	if (InteractAction)
	{
		EnhancedInput->BindAction(InteractAction, ETriggerEvent::Started, this, &ABlackEntryPlayerCharacter::TryInteract);
		bBoundAny = true;
	}
	if (FireAction)
	{
		EnhancedInput->BindAction(FireAction, ETriggerEvent::Started, this, &ABlackEntryPlayerCharacter::FireWeapon);
		bBoundAny = true;
	}
	if (AimAction)
	{
		EnhancedInput->BindAction(AimAction, ETriggerEvent::Started, this, &ABlackEntryPlayerCharacter::StartAim);
		EnhancedInput->BindAction(AimAction, ETriggerEvent::Completed, this, &ABlackEntryPlayerCharacter::StopAim);
		bBoundAny = true;
	}
	if (ReloadAction)
	{
		EnhancedInput->BindAction(ReloadAction, ETriggerEvent::Started, this, &ABlackEntryPlayerCharacter::ReloadWeapon);
		bBoundAny = true;
	}
	if (ToggleCameraAngleAction)
	{
		EnhancedInput->BindAction(ToggleCameraAngleAction, ETriggerEvent::Started, this, &ABlackEntryPlayerCharacter::ToggleBodycamAngle);
		bBoundAny = true;
	}
	if (EquipArmedAction)
	{
		EnhancedInput->BindAction(EquipArmedAction, ETriggerEvent::Started, this, &ABlackEntryPlayerCharacter::SwitchToArmedState);
		bBoundAny = true;
	}
	if (EquipUnarmedAction)
	{
		EnhancedInput->BindAction(EquipUnarmedAction, ETriggerEvent::Started, this, &ABlackEntryPlayerCharacter::SwitchToUnarmedState);
		bBoundAny = true;
	}

	bBoundExtraActions = bBoundAny;
}

void ABlackEntryPlayerCharacter::SetEquipmentState(EBlackEntryEquipmentState NewState)
{
	EquipmentState = NewState;
	const bool bArmed = (EquipmentState == EBlackEntryEquipmentState::TacticalArmed);

	if (GetFirstPersonMesh())
	{
		GetFirstPersonMesh()->SetVisibility(bArmed, true);
		if (bArmed && RifleIdleAnim)
		{
			bPlayingWalkAnim = false;
			GetFirstPersonMesh()->PlayAnimation(RifleIdleAnim, true);
		}
	}

	if (TacticalWeaponComponent)
	{
		TacticalWeaponComponent->SetWeaponVisibleAndActive(bArmed);
	}

	if (FlashlightComponent)
	{
		if (bArmed && TacticalWeaponComponent)
		{
			FlashlightComponent->AttachToComponent(TacticalWeaponComponent, FAttachmentTransformRules::KeepRelativeTransform);
			FlashlightComponent->SetRelativeLocationAndRotation(FVector(0.0f, 52.0f, 6.8f), FRotator(0.0f, 90.0f, 0.0f));
		}
		else if (GetFirstPersonCameraComponent())
		{
			FlashlightComponent->AttachToComponent(GetFirstPersonCameraComponent(), FAttachmentTransformRules::KeepRelativeTransform);
			FlashlightComponent->SetRelativeLocationAndRotation(FVector(36.0f, 12.0f, -12.0f), FRotator::ZeroRotator);
		}
		if (EquipmentState == EBlackEntryEquipmentState::Incapacitated)
		{
			FlashlightComponent->SetFlashlightEnabled(false);
		}
	}
}

void ABlackEntryPlayerCharacter::StartSprint()
{
	bSprintHeld = true;
	if (TacticalWeaponComponent)
	{
		TacticalWeaponComponent->SetAiming(false);
	}
	if (bIsCrouched)
	{
		UnCrouch();
	}
}

void ABlackEntryPlayerCharacter::StopSprint()
{
	bSprintHeld = false;
}

void ABlackEntryPlayerCharacter::ToggleCrouchState()
{
	if (bIsCrouched)
	{
		UnCrouch();
	}
	else
	{
		bSprintHeld = false;
		Crouch();
	}
}

void ABlackEntryPlayerCharacter::StartSneak()
{
	bSneakHeld = true;
	bSprintHeld = false;
}

void ABlackEntryPlayerCharacter::StopSneak()
{
	bSneakHeld = false;
}

void ABlackEntryPlayerCharacter::ToggleFlashlight()
{
	if (EquipmentState == EBlackEntryEquipmentState::Incapacitated)
	{
		return;
	}
	if (FlashlightComponent)
	{
		FlashlightComponent->ToggleFlashlight();
	}
}

void ABlackEntryPlayerCharacter::TryInteract()
{
	if (EquipmentState == EBlackEntryEquipmentState::Incapacitated)
	{
		return;
	}
	if (UObject* Obj = CurrentInteractable.GetObject())
	{
		if (IBlackEntryInteractable::Execute_CanInteract(Obj, this))
		{
			IBlackEntryInteractable::Execute_Interact(Obj, this);
			UpdateInteractionTrace();
		}
	}
}

void ABlackEntryPlayerCharacter::FireWeapon()
{
	if (EquipmentState != EBlackEntryEquipmentState::TacticalArmed || !TacticalWeaponComponent)
	{
		return;
	}
	if (bIsSprinting)
	{
		bSprintHeld = false;
	}
	if (TacticalWeaponComponent->FireShot() && RifleFireAnim && GetFirstPersonMesh())
	{
		ActionAnimHoldRemaining = 0.22f;
		GetFirstPersonMesh()->PlayAnimation(RifleFireAnim, false);
	}
}

void ABlackEntryPlayerCharacter::StartAim()
{
	if (EquipmentState != EBlackEntryEquipmentState::TacticalArmed || !TacticalWeaponComponent)
	{
		return;
	}
	bSprintHeld = false;
	TacticalWeaponComponent->SetAiming(true);
}

void ABlackEntryPlayerCharacter::StopAim()
{
	if (TacticalWeaponComponent)
	{
		TacticalWeaponComponent->SetAiming(false);
	}
}

void ABlackEntryPlayerCharacter::ReloadWeapon()
{
	if (EquipmentState != EBlackEntryEquipmentState::TacticalArmed || !TacticalWeaponComponent)
	{
		return;
	}
	TacticalWeaponComponent->StartReload();
	if (RifleReloadAnim && GetFirstPersonMesh())
	{
		ActionAnimHoldRemaining = 1.65f;
		GetFirstPersonMesh()->PlayAnimation(RifleReloadAnim, false);
	}
}

void ABlackEntryPlayerCharacter::ToggleBodycamAngle()
{
	if (const APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (PC->PlayerCameraManager)
		{
			if (UBlackEntryBodycamModifier* Mod = Cast<UBlackEntryBodycamModifier>(
				PC->PlayerCameraManager->FindCameraModifierByClass(UBlackEntryBodycamModifier::StaticClass())))
			{
				Mod->ToggleCameraAngle();
			}
		}
	}
}

void ABlackEntryPlayerCharacter::SwitchToArmedState()
{
	SetEquipmentState(EBlackEntryEquipmentState::TacticalArmed);
}

void ABlackEntryPlayerCharacter::SwitchToUnarmedState()
{
	SetEquipmentState(EBlackEntryEquipmentState::SurvivalUnarmed);
}

void ABlackEntryPlayerCharacter::UpdateMovementSpeed()
{
	UCharacterMovementComponent* MoveComp = GetCharacterMovement();
	if (!MoveComp)
	{
		return;
	}

	const bool bActuallyMoving = GetVelocity().Size2D() > (WalkSpeed * 0.4f);
	bIsSprinting = bSprintHeld && !bExhausted && !bIsCrouched && !bSneakHeld && bActuallyMoving;

	if (bIsCrouched)
	{
		MoveComp->MaxWalkSpeedCrouched = bSneakHeld ? SneakSpeed : CrouchSpeed;
		return;
	}

	if (bExhausted)
	{
		MoveComp->MaxWalkSpeed = ExhaustedWalkSpeed;
	}
	else if (bIsSprinting)
	{
		MoveComp->MaxWalkSpeed = SprintSpeed;
	}
	else if (bSneakHeld)
	{
		MoveComp->MaxWalkSpeed = SneakSpeed;
	}
	else
	{
		MoveComp->MaxWalkSpeed = WalkSpeed;
	}
}

void ABlackEntryPlayerCharacter::UpdateStamina(float DeltaTime)
{
	if (bIsSprinting)
	{
		TimeSinceSprintStopped = 0.0f;
		CurrentStamina = FMath::Max(0.0f, CurrentStamina - DeltaTime);
		if (CurrentStamina <= 0.0f)
		{
			bExhausted = true;
		}
		OnStaminaChanged.Broadcast(GetStaminaPercent());
		return;
	}

	TimeSinceSprintStopped += DeltaTime;
	if (TimeSinceSprintStopped >= StaminaRecoveryDelay && CurrentStamina < MaxStamina)
	{
		CurrentStamina = FMath::Min(MaxStamina, CurrentStamina + (StaminaRecoveryRate * DeltaTime));
		if (bExhausted && CurrentStamina >= (MaxStamina * 0.25f))
		{
			bExhausted = false;
		}
		OnStaminaChanged.Broadcast(GetStaminaPercent());
	}
}

void ABlackEntryPlayerCharacter::UpdateFlashlightPlacement(float DeltaTime)
{
	if (!FlashlightComponent || !GetFirstPersonCameraComponent())
	{
		return;
	}

	const float SpeedRatio = FMath::Clamp(GetVelocity().Size2D() / WalkSpeed, 0.0f, 1.5f);
	const FRotator TargetRot = (EquipmentState == EBlackEntryEquipmentState::TacticalArmed && TacticalWeaponComponent)
		? TacticalWeaponComponent->GetRightVector().ToOrientationRotator()
		: GetFirstPersonCameraComponent()->GetComponentRotation();
	FlashlightComponent->UpdateSwayAndLag(DeltaTime, TargetRot, SpeedRatio);
}

void ABlackEntryPlayerCharacter::UpdateInteractionTrace()
{
	UCameraComponent* Cam = GetFirstPersonCameraComponent();
	if (!Cam || !GetWorld())
	{
		return;
	}

	const FVector Start = Cam->GetComponentLocation();
	const FVector End = Start + (Cam->GetForwardVector() * InteractionDistance);

	FCollisionQueryParams Params(SCENE_QUERY_STAT(BlackEntryInteractTrace), false, this);
	FHitResult Hit;
	const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params);

	AActor* HitActor = bHit ? Hit.GetActor() : nullptr;
	const bool bImplements = HitActor && HitActor->GetClass()->ImplementsInterface(UBlackEntryInteractable::StaticClass());

	TScriptInterface<IBlackEntryInteractable> NewTarget;
	FText NewPrompt = FText::GetEmpty();

	if (bImplements && IBlackEntryInteractable::Execute_CanInteract(HitActor, this))
	{
		NewTarget.SetObject(HitActor);
		NewTarget.SetInterface(Cast<IBlackEntryInteractable>(HitActor));
		NewPrompt = IBlackEntryInteractable::Execute_GetInteractionPrompt(HitActor);
	}

	if (NewTarget.GetObject() != CurrentInteractable.GetObject() || !NewPrompt.EqualTo(CurrentInteractionPrompt))
	{
		CurrentInteractable = NewTarget;
		CurrentInteractionPrompt = NewPrompt;
		OnInteractionTargetChanged.Broadcast(CurrentInteractable.GetObject() != nullptr, CurrentInteractionPrompt);
	}
}

void ABlackEntryPlayerCharacter::UpdateLocomotionState(float DeltaTime)
{
	constexpr float MinimumGaitSpeed = 12.0f;

	StrideState.bFootfallThisFrame = false;

	UCharacterMovementComponent* MoveComp = GetCharacterMovement();
	const FVector Velocity = GetVelocity();
	const float HorizSpeed = Velocity.Size2D();
	const bool bGrounded = MoveComp && !MoveComp->IsFalling();

	StrideState.bGrounded = bGrounded;
	StrideState.bSprinting = bIsSprinting;
	StrideState.bCrouching = bIsCrouched;
	StrideState.bAiming = (EquipmentState == EBlackEntryEquipmentState::TacticalArmed)
		&& TacticalWeaponComponent && TacticalWeaponComponent->IsAiming();
	StrideState.SpeedCmPerSec = HorizSpeed;
	StrideState.NormalizedSpeed = FMath::Clamp(HorizSpeed / FMath::Max(WalkSpeed, 1.0f), 0.0f, 2.0f);

	// --- Gait phase: advanced by distance travelled, so the cadence always matches real ground speed. ---
	const float CycleScale = (bIsCrouched ? 0.62f : 1.0f) * (bIsSprinting ? 1.45f : 1.0f);
	StrideState.CycleLengthCm = 240.0f * CycleScale;

	const bool bGaitActive = bGrounded && HorizSpeed > MinimumGaitSpeed;
	if (bGaitActive)
	{
		// One full cycle == two steps, i.e. 2*PI of phase per CycleLengthCm travelled.
		PhaseAccumulator += (2.0f * PI) * (HorizSpeed / StrideState.CycleLengthCm) * DeltaTime;
		PhaseAccumulator = FMath::Fmod(PhaseAccumulator, 2.0f * PI);

		// Footfalls sit at Phase 0 and Phase PI: a change of the half-cycle index is exactly one landing.
		const int32 HalfCycleIndex = static_cast<int32>(FMath::FloorToInt(PhaseAccumulator / PI)) & 1;
		if (HalfCycleIndex != LastStepIndex)
		{
			LastStepIndex = HalfCycleIndex;
			StrideState.bFootfallThisFrame = true;
			StrideState.bLeftFoot = (HalfCycleIndex == 0);
			StepImpulseDecay = 1.0f;
			EmitFootstep(FMath::Clamp(HorizSpeed / FMath::Max(SprintSpeed, 1.0f), 0.25f, 1.0f));
		}
	}

	StepImpulseDecay = FMath::Max(0.0f, StepImpulseDecay - DeltaTime * 6.5f);
	StrideState.StepImpulse = StepImpulseDecay * StepImpulseDecay;

	StrideState.Phase = PhaseAccumulator;
	StrideState.PhaseSin = FMath::Sin(PhaseAccumulator);
	StrideState.PhaseCos = FMath::Cos(PhaseAccumulator);

	// BobZ minimum coincides with a footfall -> -cos(2*Phase); SwayY is one lateral sway per gait cycle.
	const float GaitWeight = bGaitActive ? 1.0f : 0.0f;
	StrideState.BobZ = -FMath::Cos(2.0f * PhaseAccumulator) * GaitWeight;
	StrideState.SwayY = FMath::Sin(PhaseAccumulator) * GaitWeight;

	// --- Look velocity taken from the control rotation (deg/s): DPI and frame-rate independent. ---
	float YawSpeed = 0.0f;
	float PitchSpeed = 0.0f;
	if (const AController* Ctrl = GetController())
	{
		const FRotator ControlRot = Ctrl->GetControlRotation();
		if (bAngularVelocityInitialized && DeltaTime > UE_KINDA_SMALL_NUMBER)
		{
			YawSpeed = FMath::FindDeltaAngleDegrees(PrevControlYaw, ControlRot.Yaw) / DeltaTime;
			PitchSpeed = (ControlRot.Pitch - PrevControlPitch) / DeltaTime;
		}
		PrevControlYaw = ControlRot.Yaw;
		PrevControlPitch = ControlRot.Pitch;
		bAngularVelocityInitialized = true;
	}

	const float AngularBlend = FMath::Clamp(DeltaTime * 12.0f, 0.0f, 1.0f);
	SmoothedYawSpeed = FMath::Lerp(SmoothedYawSpeed, YawSpeed, AngularBlend);
	SmoothedPitchSpeed = FMath::Lerp(SmoothedPitchSpeed, PitchSpeed, AngularBlend);
	StrideState.AngularYawSpeed = SmoothedYawSpeed;
	StrideState.AngularPitchSpeed = SmoothedPitchSpeed;

	// --- Local acceleration and lateral velocity, used for the lean / inertia response. ---
	const float ForwardSpeed = FVector::DotProduct(Velocity, GetActorForwardVector());
	if (DeltaTime > UE_KINDA_SMALL_NUMBER)
	{
		const float RawAccel = (ForwardSpeed - PrevForwardSpeed) / DeltaTime;
		SmoothedForwardAccel = FMath::Lerp(SmoothedForwardAccel, RawAccel, FMath::Clamp(DeltaTime * 8.0f, 0.0f, 1.0f));
	}
	PrevForwardSpeed = ForwardSpeed;
	StrideState.ForwardAccelCm = SmoothedForwardAccel;
	StrideState.LateralInput = FMath::Clamp(
		FVector::DotProduct(Velocity, GetActorRightVector()) / FMath::Max(WalkSpeed, 1.0f), -1.0f, 1.0f);
}

void ABlackEntryPlayerCharacter::EmitFootstep(float Strength)
{
	// The project currently ships no footstep audio assets. This event is the single attach point for
	// surface-aware footstep sound; camera, weapon and animation already read the same footfall frame.
	OnFootstep.Broadcast(StrideState.bLeftFoot, Strength, TraceGroundSurface());
}

EPhysicalSurface ABlackEntryPlayerCharacter::TraceGroundSurface() const
{
	UWorld* World = GetWorld();
	const UCapsuleComponent* Capsule = GetCapsuleComponent();
	if (!World || !Capsule)
	{
		return SurfaceType_Default;
	}

	const FVector Start = GetActorLocation();
	const FVector End = Start - FVector(0.0f, 0.0f, Capsule->GetScaledCapsuleHalfHeight() + 40.0f);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BlackEntryFootstep), true, this);
	Params.bReturnPhysicalMaterial = true;

	FHitResult GroundHit;
	if (World->LineTraceSingleByChannel(GroundHit, Start, End, ECC_Visibility, Params))
	{
		return UPhysicalMaterial::DetermineSurfaceType(GroundHit.PhysMaterial.Get());
	}
	return SurfaceType_Default;
}
