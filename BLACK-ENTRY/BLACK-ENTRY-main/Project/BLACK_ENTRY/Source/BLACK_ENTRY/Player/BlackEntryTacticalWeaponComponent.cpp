// Copyright BLACK ENTRY Studio. All Rights Reserved.

#include "Player/BlackEntryTacticalWeaponComponent.h"
#include "Player/BlackEntryBodycamModifier.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "UObject/ConstructorHelpers.h"
#include "Engine/World.h"
#include "BLACK_ENTRY.h"

namespace
{
	const FName GripSocketName(TEXT("HandGrip_R"));
	const FName SupportWristBoneName(TEXT("wrist_L"));
	constexpr float MinimumUnitScale = 1.0e-4f;
}

UBlackEntryTacticalWeaponComponent::UBlackEntryTacticalWeaponComponent()
{
	PrimaryComponentTick.bCanEverTick = true;

	RifleMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RifleMesh"));
	RifleMesh->SetupAttachment(this);
	RifleMesh->SetCollisionProfileName(TEXT("NoCollision"));
	RifleMesh->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;
	RifleMesh->CastShadow = false;
	RifleMesh->SetRelativeScale3D(FVector(0.92f));

	// SM_AR15_Clean points +Y forward with bare flat-top rail (no double rear iron sight)
	static ConstructorHelpers::FObjectFinder<UStaticMesh> AR15Mesh(TEXT("/Game/BLACK_ENTRY/Meshes_Real/SM_AR15_Clean.SM_AR15_Clean"));
	if (AR15Mesh.Succeeded())
	{
		RifleMesh->SetStaticMesh(AR15Mesh.Object);
	}
	else
	{
		static ConstructorHelpers::FObjectFinder<UStaticMesh> FallbackMesh(TEXT("/Game/FPS_Weapon_Bundle/Weapons/Meshes/AR4/SM_AR4.SM_AR4"));
		if (FallbackMesh.Succeeded())
		{
			RifleMesh->SetStaticMesh(FallbackMesh.Object);
		}
	}

	// Single clean EOTech Holographic sight seated flush onto upper receiver Picatinny rail (Z = 8.8 cm)
	OpticMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("OpticMesh"));
	OpticMesh->SetupAttachment(RifleMesh);
	OpticMesh->SetCollisionProfileName(TEXT("NoCollision"));
	OpticMesh->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;
	OpticMesh->CastShadow = false;
	OpticMesh->SetRelativeLocation(FVector(0.0f, 13.0f, 8.8f));
	OpticMesh->SetRelativeScale3D(FVector(0.62f));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> HoloMesh(TEXT("/Game/BLACK_ENTRY/Meshes_Real/SM_HoloSight.SM_HoloSight"));
	if (HoloMesh.Succeeded())
	{
		OpticMesh->SetStaticMesh(HoloMesh.Object);
	}

	// Suppressor rotated +90 deg Yaw onto +Y barrel centerline; its local X axis becomes the bore axis
	SuppressorMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SuppressorMesh"));
	SuppressorMesh->SetupAttachment(RifleMesh);
	SuppressorMesh->SetCollisionProfileName(TEXT("NoCollision"));
	SuppressorMesh->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;
	SuppressorMesh->CastShadow = false;
	SuppressorMesh->SetRelativeLocationAndRotation(FVector(0.0f, 51.5f, 6.2f), FRotator(0.0f, 90.0f, 0.0f));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SuppMesh(TEXT("/Game/FPS_Weapon_Bundle/Weapons/Meshes/Accessories/SM_Suppressor5.SM_Suppressor5"));
	if (SuppMesh.Succeeded())
	{
		SuppressorMesh->SetStaticMesh(SuppMesh.Object);
	}

	GripMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GripMesh"));
	GripMesh->SetupAttachment(RifleMesh);
	GripMesh->SetCollisionProfileName(TEXT("NoCollision"));
	GripMesh->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;
	GripMesh->CastShadow = false;
	GripMesh->SetRelativeLocation(FVector(0.0f, 25.5f, 2.2f));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> VgripMesh(TEXT("/Game/FPS_Weapon_Bundle/Weapons/Meshes/Accessories/SM_Vertgrip.SM_Vertgrip"));
	if (VgripMesh.Succeeded())
	{
		GripMesh->SetStaticMesh(VgripMesh.Object);
	}

	MuzzleFlashLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("MuzzleFlashLight"));
	MuzzleFlashLight->SetupAttachment(this);
	MuzzleFlashLight->SetIntensityUnits(ELightUnits::Lumens);
	MuzzleFlashLight->SetLightColor(FLinearColor(1.0f, 0.72f, 0.35f));
	MuzzleFlashLight->Intensity = 0.0f;
	MuzzleFlashLight->AttenuationRadius = 650.0f;
	MuzzleFlashLight->CastShadows = false;
	MuzzleFlashLight->SetVisibility(false);
}

void UBlackEntryTacticalWeaponComponent::BeginPlay()
{
	Super::BeginPlay();
	CurrentAmmo = MagazineSize;
	BuildWeaponRig();
}

void UBlackEntryTacticalWeaponComponent::BuildWeaponRig(const FVector& AimForwardWorld, const FVector& AimUpWorld)
{
	USceneComponent* SocketParent = GetAttachParent();
	USkeletalMeshComponent* ArmsMesh = Cast<USkeletalMeshComponent>(SocketParent);
	if (!ArmsMesh)
	{
		UE_LOG(LogBLACK_ENTRY, Warning, TEXT("Weapon rig: attach parent is not a SkeletalMeshComponent; keeping current transform."));
		bRigBuilt = true;
		return;
	}

	// --- 1. Attach scale: authored 1:1 in cm under a socket that carries the armature scale. ---
	const FTransform SocketWorld = ArmsMesh->GetSocketTransform(GripSocketName, RTS_World);
	const FVector SocketScale = SocketWorld.GetScale3D();

	FVector ComponentScale = FVector::OneVector;
	if (WeaponScaleOverride > 0.0f)
	{
		ComponentScale = FVector(WeaponScaleOverride);
	}
	else
	{
		ComponentScale = FVector(
			SocketScale.X > MinimumUnitScale ? 1.0f / SocketScale.X : 1.0f,
			SocketScale.Y > MinimumUnitScale ? 1.0f / SocketScale.Y : 1.0f,
			SocketScale.Z > MinimumUnitScale ? 1.0f / SocketScale.Z : 1.0f);
	}
	SetRelativeScale3D(ComponentScale);

	// --- 2. Bore axis: this component's local +Y is the barrel, so its relative rotation must map +Y
	// onto the player's aim direction, expressed in the socket's local frame. Deriving it against the
	// live socket keeps the rifle glued to the grip without any hard-coded alignment guess. ---
	const FQuat SocketWorldRot = SocketWorld.GetRotation();
	const FQuat InvSocketRot = SocketWorldRot.Inverse();

	FVector AimForward = AimForwardWorld;
	FVector AimUp = AimUpWorld;
	if (AimForward.IsNearlyZero())
	{
		AimForward = GetOwner() ? GetOwner()->GetActorForwardVector() : FVector::ForwardVector;
	}
	if (AimUp.IsNearlyZero())
	{
		AimUp = GetOwner() ? GetOwner()->GetActorUpVector() : FVector::UpVector;
	}

	FVector BoreLocal = (InvSocketRot * AimForward).GetSafeNormal();
	if (BoreLocal.IsNearlyZero())
	{
		BoreLocal = FVector::ForwardVector;
	}

	FVector UpLocal = InvSocketRot * AimUp;
	UpLocal -= BoreLocal * FVector::DotProduct(UpLocal, BoreLocal);
	if (UpLocal.IsNearlyZero())
	{
		UpLocal = (FVector::UpVector - BoreLocal * FVector::DotProduct(FVector::UpVector, BoreLocal)).GetSafeNormal();
	}
	UpLocal = UpLocal.GetSafeNormal();

	// Local Y follows the bore, local Z is up: the rifle sits upright along the aim direction.
	const FQuat DerivedRotation = FRotationMatrix::MakeFromYZ(BoreLocal, UpLocal).ToQuat();
	BaseRotation = (DerivedRotation.Rotator() + WeaponCalibrationOffset).GetNormalized();
	BaseLocation = FVector::ZeroVector;

	SetRelativeLocationAndRotation(BaseLocation, BaseRotation);
	CurrentLocalLoc = BaseLocation;
	CurrentLocalRot = BaseRotation;

	// --- 3. Muzzle light belongs to the suppressor, seated on its real front face. ---
	if (MuzzleFlashLight && SuppressorMesh)
	{
		MuzzleFlashLight->AttachToComponent(SuppressorMesh, FAttachmentTransformRules::KeepRelativeTransform);
		USkeletalMeshComponent* UnusedSkeletal = nullptr;
		(void)UnusedSkeletal;
		const FVector SuppressorExtent = SuppressorMesh->GetStaticMesh()
			? SuppressorMesh->GetStaticMesh()->GetBounds().BoxExtent
			: FVector(10.0f, 2.0f, 2.0f);
		MuzzleFlashLight->SetRelativeLocation(FVector(SuppressorExtent.X + 3.0f, 0.0f, 0.0f));
	}

	// The first-person weapon accepts the dedicated viewmodel light (channel 1) on top of normal
	// world lighting (channel 0), so it stays readable in dark areas without touching the level.
	for (UStaticMeshComponent* Part : { RifleMesh.Get(), OpticMesh.Get(), SuppressorMesh.Get(), GripMesh.Get() })
	{
		if (Part)
		{
			Part->SetLightingChannels(true, true, false);
		}
	}

	if (ArmsMesh->DoesSocketExist(SupportWristBoneName))
	{
		const float SupportDist = FVector::Dist(SocketWorld.GetLocation(),
			ArmsMesh->GetSocketTransform(SupportWristBoneName, RTS_World).GetLocation());
		UE_LOG(LogBLACK_ENTRY, Log, TEXT("Weapon rig: support hand is %.1f cm from the firing-hand socket."), SupportDist);
	}

	bRigBuilt = true;

	UE_LOG(LogBLACK_ENTRY, Log,
		TEXT("Weapon rig: socketScale=(%.1f, %.1f, %.1f) componentScale=(%.4f, %.4f, %.4f) boreLocal=(%.3f, %.3f, %.3f) baseRot=(%.2f, %.2f, %.2f)"),
		SocketScale.X, SocketScale.Y, SocketScale.Z,
		ComponentScale.X, ComponentScale.Y, ComponentScale.Z,
		BoreLocal.X, BoreLocal.Y, BoreLocal.Z,
		BaseRotation.Pitch, BaseRotation.Yaw, BaseRotation.Roll);
}

FTransform UBlackEntryTacticalWeaponComponent::GetMuzzleWorldTransform() const
{
	const UStaticMeshComponent* Host = (SuppressorMesh && SuppressorMesh->GetStaticMesh()) ? SuppressorMesh : RifleMesh;
	if (!Host)
	{
		return GetComponentTransform();
	}

	USceneComponent* HostScene = const_cast<USceneComponent*>(Cast<USceneComponent>(Host));
	const FTransform HostTransform = HostScene->GetComponentTransform();

	FVector LocalMuzzleOffset = FVector::ZeroVector;
	if (const UStaticMesh* Mesh = Host->GetStaticMesh())
	{
		const FVector Extent = Mesh->GetBounds().BoxExtent;
		// Suppressor is treated as an X-aligned cylinder on the barrel; the rifle itself points +Y.
		LocalMuzzleOffset = (Host == SuppressorMesh)
			? FVector(Extent.X, 0.0f, 0.0f)
			: FVector(0.0f, Extent.Y, 0.0f);
	}

	const FTransform LocalOffset(FRotator::ZeroRotator, LocalMuzzleOffset);
	return LocalOffset * HostTransform;
}

FVector UBlackEntryTacticalWeaponComponent::GetMuzzleWorldLocation() const
{
	return GetMuzzleWorldTransform().GetLocation();
}

FVector UBlackEntryTacticalWeaponComponent::GetBoreDirection() const
{
	const bool bUseSuppressor = SuppressorMesh && SuppressorMesh->GetStaticMesh();
	const FTransform HostTransform = bUseSuppressor
		? SuppressorMesh->GetComponentTransform()
		: (RifleMesh ? RifleMesh->GetComponentTransform() : GetComponentTransform());

	// Suppressor local +X and rifle local +Y both point down the barrel.
	const EAxis::Type BoreAxis = bUseSuppressor ? EAxis::X : EAxis::Y;
	return HostTransform.GetUnitAxis(BoreAxis).GetSafeNormal();
}

void UBlackEntryTacticalWeaponComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (CooldownRemaining > 0.0f)
	{
		CooldownRemaining = FMath::Max(0.0f, CooldownRemaining - DeltaTime);
	}

	if (bIsReloading)
	{
		ReloadRemaining -= DeltaTime;
		if (ReloadRemaining <= 0.0f)
		{
			FinishReload();
		}
	}

	if (MuzzleLightRemaining > 0.0f)
	{
		MuzzleLightRemaining = FMath::Max(0.0f, MuzzleLightRemaining - DeltaTime);
		if (MuzzleLightRemaining <= 0.0f && MuzzleFlashLight)
		{
			MuzzleFlashLight->SetIntensity(0.0f);
			MuzzleFlashLight->SetVisibility(false);
		}
	}

	KickBackX = FMath::FInterpTo(KickBackX, 0.0f, DeltaTime, 18.0f);
	KickPitch = FMath::FInterpTo(KickPitch, 0.0f, DeltaTime, 16.0f);
}

void UBlackEntryTacticalWeaponComponent::SetWeaponVisibleAndActive(bool bActive)
{
	bIsActive = bActive;
	if (!bIsActive)
	{
		bIsAiming = false;
		bIsReloading = false;
		if (MuzzleFlashLight)
		{
			MuzzleFlashLight->SetVisibility(false);
		}
	}
	if (RifleMesh)
	{
		RifleMesh->SetVisibility(bIsActive, true);
	}
}

void UBlackEntryTacticalWeaponComponent::SetAiming(bool bNewAiming)
{
	if (!bIsActive || bIsReloading)
	{
		bIsAiming = false;
		return;
	}
	bIsAiming = bNewAiming;
}

bool UBlackEntryTacticalWeaponComponent::FireShot()
{
	if (!bIsActive || bIsReloading || CooldownRemaining > 0.0f)
	{
		return false;
	}

	if (CurrentAmmo <= 0)
	{
		StartReload();
		return false;
	}

	CurrentAmmo--;
	CooldownRemaining = FireCooldown;
	OnAmmoChanged.Broadcast(CurrentAmmo, MagazineSize);

	KickBackX = -4.5f;
	KickPitch = 3.0f;
	// A 0.045 s / 36 lumen pop was invisible in capture (intensity sampled 0 on every frame).
	// 75 ms at 2600 lumens is still a single-frame muzzle flash at gameplay frame rates but is
	// bright enough to read in a night scene and to survive coarse frame sampling.
	MuzzleLightRemaining = 0.075f;
	if (MuzzleFlashLight)
	{
		MuzzleFlashLight->SetVisibility(true);
		MuzzleFlashLight->SetIntensity(2600.0f);
	}

	if (const APawn* OwnerPawn = Cast<APawn>(GetOwner()))
	{
		if (const APlayerController* PC = Cast<APlayerController>(OwnerPawn->GetController()))
		{
			if (PC->PlayerCameraManager)
			{
				if (UBlackEntryBodycamModifier* Mod = Cast<UBlackEntryBodycamModifier>(
					PC->PlayerCameraManager->FindCameraModifierByClass(UBlackEntryBodycamModifier::StaticClass())))
				{
					const float YawJitter = FMath::FRandRange(-4.2f, 4.2f);
					const float RollJitter = FMath::FRandRange(-6.5f, 6.5f);
					Mod->AddRecoilImpulse(13.5f, YawJitter, RollJitter);
				}
			}
		}
	}

	if (UWorld* World = GetWorld())
	{
		const FVector MuzzleLocation = GetMuzzleWorldLocation();
		const FVector BoreDir = GetBoreDirection();
		const FVector TraceEnd = MuzzleLocation + BoreDir * BallisticRange;

		FCollisionQueryParams Params(SCENE_QUERY_STAT(BlackEntryM4Shot), false, GetOwner());
		FHitResult Hit;
		if (World->LineTraceSingleByChannel(Hit, MuzzleLocation, TraceEnd, ECC_Visibility, Params))
		{
			if (UPrimitiveComponent* HitPrim = Hit.GetComponent())
			{
				if (HitPrim->IsSimulatingPhysics())
				{
					HitPrim->AddImpulseAtLocation(BoreDir * ImpactImpulse, Hit.ImpactPoint);
				}
			}
		}
	}

	return true;
}

void UBlackEntryTacticalWeaponComponent::StartReload()
{
	if (!bIsActive || bIsReloading || CurrentAmmo >= MagazineSize)
	{
		return;
	}
	bIsAiming = false;
	bIsReloading = true;
	ReloadRemaining = ReloadDuration;
}

void UBlackEntryTacticalWeaponComponent::FinishReload()
{
	bIsReloading = false;
	CurrentAmmo = MagazineSize;
	OnAmmoChanged.Broadcast(CurrentAmmo, MagazineSize);
}

void UBlackEntryTacticalWeaponComponent::UpdateWeaponPose(float DeltaTime, const FBlackEntryStrideState& Stride)
{
	if (!bIsActive)
	{
		return;
	}

	if (!bRigBuilt)
	{
		BuildWeaponRig();
	}

	IdleTime += DeltaTime;

	const float MoveScale = FMath::Clamp(Stride.NormalizedSpeed, 0.0f, 1.6f);
	const float SprintMul = Stride.bSprinting ? SprintMotionMultiplier : 1.0f;
	const float IdleBlend = FMath::Clamp(1.0f - MoveScale * 1.6f, 0.0f, 1.0f);
	const float AimScale = bIsAiming ? 0.40f : 1.0f;

	// Free-aim lead is driven by angular velocity (deg/s), never by raw per-frame mouse deltas.
	const float TargetFreeYaw = FMath::Clamp(Stride.AngularYawSpeed * FreeAimYawPerDegPerSec, -MaxFreeAimYaw, MaxFreeAimYaw) * AimScale;
	const float TargetFreePitch = FMath::Clamp(-Stride.AngularPitchSpeed * FreeAimPitchPerDegPerSec, -MaxFreeAimPitch, MaxFreeAimPitch) * AimScale;
	FreeAimYaw = FMath::FInterpTo(FreeAimYaw, TargetFreeYaw, DeltaTime, bIsAiming ? 7.5f : 3.4f);
	FreeAimPitch = FMath::FInterpTo(FreeAimPitch, TargetFreePitch, DeltaTime, bIsAiming ? 7.5f : 3.4f);

	// Every offset below is authored in centimetres. The parent is the HandGrip_R socket, which carries
	// the armature's 100x scale, so a component-relative translation of 1 unit is 100 cm in the world:
	// convert at the end with the same compensation used for the child scale.
	FVector LocOffsetCm = FVector::ZeroVector;
	FRotator TargetRot = BaseRotation;

	// --- Stance offsets (previously authored but overwritten, so they never reached the screen) ---
	if (bIsAiming)
	{
		LocOffsetCm += AimOffsetLocation;
		TargetRot += AimOffsetRotation;
	}
	else if (Stride.bSprinting)
	{
		LocOffsetCm += SprintOffsetLocation;
		TargetRot += SprintOffsetRotation;
	}

	// --- Locomotion response, locked to the shared stride phase ---
	LocOffsetCm.Z += Stride.BobZ * WalkBobCm * MoveScale * SprintMul;
	LocOffsetCm.X += Stride.SwayY * WalkSwayCm * MoveScale;

	// Component space: +Y is the bore, so Roll tilts the muzzle up/down and Pitch cants around the barrel.
	TargetRot.Roll += Stride.BobZ * 0.35f * MoveScale + StepKickDegrees * Stride.StepImpulse;
	TargetRot.Pitch += Stride.SwayY * 0.50f * MoveScale;

	// --- Free aim ---
	TargetRot.Yaw += FreeAimYaw;
	TargetRot.Roll += FreeAimPitch;

	// --- Idle life: breathing plus a slow weight shift, faded out as soon as the player moves ---
	LocOffsetCm.Z += FMath::Sin(IdleTime * 1.90f) * BreathCm * IdleBlend;
	LocOffsetCm.X += FMath::Sin(IdleTime * 0.90f + 1.10f) * BreathCm * 0.35f * IdleBlend;
	TargetRot.Pitch += FMath::Sin(IdleTime * 1.35f + 0.40f) * BreathRollDegrees * IdleBlend;
	TargetRot.Yaw += FMath::Sin(IdleTime * 0.62f) * 0.12f * IdleBlend;

	// --- Recoil ---
	LocOffsetCm.Y += KickBackX;
	TargetRot.Roll += KickPitch * 0.60f;

	// cm -> socket units, so the authored amplitudes reach the screen at their real size.
	const FVector CmToSocketUnits = GetRelativeScale3D();
	const FVector TargetLoc = BaseLocation + LocOffsetCm * CmToSocketUnits;

	const float InterpSpeed = bIsAiming ? 18.0f : 14.0f;
	CurrentLocalLoc = FMath::VInterpTo(CurrentLocalLoc, TargetLoc, DeltaTime, InterpSpeed);
	CurrentLocalRot = FMath::RInterpTo(CurrentLocalRot, TargetRot, DeltaTime, InterpSpeed);

	SetRelativeLocationAndRotation(CurrentLocalLoc, CurrentLocalRot);
}
