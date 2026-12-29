// Copyright BLACK ENTRY Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "Player/BlackEntryLocomotionTypes.h"
#include "BlackEntryTacticalWeaponComponent.generated.h"

class UStaticMeshComponent;
class UPointLightComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnWeaponAmmoChanged, int32, CurrentAmmo, int32, MagazineSize);

/**
 * First-person tactical M4A1/AR4 carbine component with T4 optic, suppressor, and vertical foregrip.
 *
 * Attachment architecture (Stage 1 rewrite):
 *  - The component hangs on the authored bone socket "HandGrip_R" of the first-person arms mesh.
 *    That socket carries the armature's 100x scale, so the component's relative scale is derived as
 *    its inverse (net world scale == 1.0) and every offset below is authored in centimetres.
 *  - The bore axis is no longer compared against a hard-coded direction vector. It is derived from
 *    the actual rig: barrel forward == (left wrist - right grip), i.e. the physical line the rifle
 *    follows from the firing hand to the support hand, with WeaponCalibrationOffset for fine tuning.
 *  - Muzzle position/direction are queried from the suppressor's real geometry, so traces, muzzle
 *    light and future VFX all originate at the actual muzzle.
 *  - Motion (bob, sway, breath, step kick, recoil) is driven by the single FBlackEntryStrideState
 *    produced by the character, so weapon, camera and footsteps share one clock.
 */
UCLASS(ClassGroup = (BlackEntry), meta = (BlueprintSpawnableComponent))
class BLACK_ENTRY_API UBlackEntryTacticalWeaponComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UBlackEntryTacticalWeaponComponent();

	UFUNCTION(BlueprintCallable, Category = "BLACK ENTRY|Weapon")
	void SetWeaponVisibleAndActive(bool bActive);

	UFUNCTION(BlueprintCallable, Category = "BLACK ENTRY|Weapon")
	void SetAiming(bool bNewAiming);

	UFUNCTION(BlueprintCallable, Category = "BLACK ENTRY|Weapon")
	bool FireShot();

	UFUNCTION(BlueprintCallable, Category = "BLACK ENTRY|Weapon")
	void StartReload();

	UFUNCTION(BlueprintPure, Category = "BLACK ENTRY|Weapon")
	bool IsAiming() const { return bIsAiming; }

	UFUNCTION(BlueprintPure, Category = "BLACK ENTRY|Weapon")
	bool IsReloading() const { return bIsReloading; }

	UFUNCTION(BlueprintPure, Category = "BLACK ENTRY|Weapon")
	int32 GetCurrentAmmo() const { return CurrentAmmo; }

	UFUNCTION(BlueprintPure, Category = "BLACK ENTRY|Weapon")
	int32 GetMagazineSize() const { return MagazineSize; }

	/** World-space muzzle transform: origin at the suppressor front face, X axis = bore direction. */
	UFUNCTION(BlueprintPure, Category = "BLACK ENTRY|Weapon")
	FTransform GetMuzzleWorldTransform() const;

	UFUNCTION(BlueprintPure, Category = "BLACK ENTRY|Weapon")
	FVector GetMuzzleWorldLocation() const;

	UFUNCTION(BlueprintPure, Category = "BLACK ENTRY|Weapon")
	FVector GetBoreDirection() const;

	/**
	 * Rebuilds the authored attachment transform from the live rig. Safe to call again after anim/scale changes.
	 * AimForwardWorld / AimUpWorld are the world-space direction and up vector the barrel must follow in the
	 * current pose; when left zero the owning pawn's actor axes are used.
	 */
	UFUNCTION(BlueprintCallable, Category = "BLACK ENTRY|Weapon")
	void BuildWeaponRig(const FVector& AimForwardWorld = FVector::ZeroVector, const FVector& AimUpWorld = FVector::ZeroVector);

	/** Feeds the shared stride sample; drives bob, sway, breathing, step kick and stance. */
	void UpdateWeaponPose(float DeltaTime, const FBlackEntryStrideState& Stride);

	UPROPERTY(BlueprintAssignable, Category = "BLACK ENTRY|Weapon")
	FOnWeaponAmmoChanged OnAmmoChanged;

protected:
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> RifleMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> OpticMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> SuppressorMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> GripMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPointLightComponent> MuzzleFlashLight;

	/** Extra rotation applied on top of the physically derived bore axis. Tuning only; zero is correct. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Attachment")
	FRotator WeaponCalibrationOffset = FRotator::ZeroRotator;

	/** Forces the derived socket-scale compensation (0 = derive from socket, >0 = use this scale). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Attachment")
	float WeaponScaleOverride = 0.0f;

	/** Aiming stance offset, relative to the derived base pose (component space, cm / deg). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Stance")
	FVector AimOffsetLocation = FVector(0.0f, 1.4f, 0.9f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Stance")
	FRotator AimOffsetRotation = FRotator(0.0f, 0.0f, -3.0f);

	/** Sprint low-ready stance offset, relative to the derived base pose. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Stance")
	FVector SprintOffsetLocation = FVector(0.0f, -2.0f, -3.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Stance")
	FRotator SprintOffsetRotation = FRotator(0.0f, 6.0f, -10.0f);

	/** Vertical bob amplitude while walking, in cm (scaled by normalized speed). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Motion", meta = (ClampMin = "0.0"))
	float WalkBobCm = 1.15f;

	/** Lateral sway amplitude while walking, in cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Motion", meta = (ClampMin = "0.0"))
	float WalkSwayCm = 0.55f;

	/** Multiplier applied to bob/sway while sprinting. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Motion", meta = (ClampMin = "1.0"))
	float SprintMotionMultiplier = 1.85f;

	/** Stationary breathing translation, in cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Motion", meta = (ClampMin = "0.0"))
	float BreathCm = 0.35f;

	/** Stationary breathing cant, in degrees. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Motion", meta = (ClampMin = "0.0"))
	float BreathRollDegrees = 0.32f;

	/** Extra muzzle dip applied on each footfall, in degrees. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Motion", meta = (ClampMin = "0.0"))
	float StepKickDegrees = 0.55f;

	/** Free-aim lead per degree/second of look velocity. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|BodycamFreeAim")
	float FreeAimYawPerDegPerSec = 0.05f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|BodycamFreeAim")
	float FreeAimPitchPerDegPerSec = 0.04f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|BodycamFreeAim")
	float MaxFreeAimYaw = 8.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|BodycamFreeAim")
	float MaxFreeAimPitch = 6.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Ballistics")
	int32 MagazineSize = 30;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Ballistics")
	float FireCooldown = 0.105f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Ballistics")
	float ReloadDuration = 1.65f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Ballistics")
	float BallisticRange = 18000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Ballistics")
	float ImpactImpulse = 24000.0f;

private:
	void FinishReload();

	/** Derived authored attachment pose (component-relative, before stance/motion offsets). */
	FVector BaseLocation = FVector::ZeroVector;
	FRotator BaseRotation = FRotator::ZeroRotator;

	bool bRigBuilt = false;
	bool bIsActive = true;
	bool bIsAiming = false;
	bool bIsReloading = false;
	int32 CurrentAmmo = 30;

	float CooldownRemaining = 0.0f;
	float ReloadRemaining = 0.0f;
	float MuzzleLightRemaining = 0.0f;
	float KickBackX = 0.0f;
	float KickPitch = 0.0f;

	float IdleTime = 0.0f;
	float FreeAimYaw = 0.0f;
	float FreeAimPitch = 0.0f;
	FVector CurrentLocalLoc = FVector::ZeroVector;
	FRotator CurrentLocalRot = FRotator::ZeroRotator;
};
