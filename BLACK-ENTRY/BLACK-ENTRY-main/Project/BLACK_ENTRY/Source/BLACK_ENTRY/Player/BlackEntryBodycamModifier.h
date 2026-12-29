// Copyright BLACK ENTRY Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraModifier.h"
#include "Player/BlackEntryLocomotionTypes.h"
#include "BlackEntryBodycamModifier.generated.h"

class UMaterialInterface;

UENUM(BlueprintType)
enum class EBlackEntryBodycamAngle : uint8
{
	ChestRig UMETA(DisplayName = "Chest / Shoulder Bodycam"),
	HelmetEye UMETA(DisplayName = "Helmet / Eye Level")
};

/**
 * BODYCAM-inspired physical camera modifier.
 *
 * Stage 4/10/12/13 changes:
 *  - Consumes the single authoritative FBlackEntryStrideState instead of running its own sine phase,
 *    so camera bob, weapon bob and footstep events cannot drift apart at any speed or frame rate.
 *  - Turn inertia is computed from smoothed angular velocity (deg/s), never from raw per-frame
 *    mouse deltas, so it is frame-rate and DPI independent.
 *  - This modifier is the single owner of the gameplay FOV.
 *  - Post process is opt-in per effect, the lens blendable is inserted once, and no unrelated
 *    environmental property (exposure method aside) is forced unless explicitly enabled.
 */
UCLASS()
class BLACK_ENTRY_API UBlackEntryBodycamModifier : public UCameraModifier
{
	GENERATED_BODY()

public:
	UBlackEntryBodycamModifier();

	/** Feeds the shared locomotion sample produced once per frame by the character. */
	void UpdateStrideState(const FBlackEntryStrideState& InStride);

	/** Adds a physical weapon recoil jolt (pitch kick up, slight yaw/roll twist). */
	void AddRecoilImpulse(float PitchKick, float YawKick, float RollKick);

	/** Registers a one-shot landing shock impulse (velocity Z downward). */
	void NotifyLanded(float ImpactSpeed);

	UFUNCTION(BlueprintCallable, Category = "BLACK ENTRY|Camera")
	void ToggleCameraAngle();

	UFUNCTION(BlueprintPure, Category = "BLACK ENTRY|Camera")
	EBlackEntryBodycamAngle GetCameraAngle() const { return CameraAngle; }

	// --- Runtime configurability / accessibility toggles -------------------------------

	UFUNCTION(BlueprintCallable, Category = "BLACK ENTRY|Camera|Config")
	void SetBodycamPostProcessEnabled(bool bEnabled) { bEnableBodycamPostProcess = bEnabled; }

	UFUNCTION(BlueprintCallable, Category = "BLACK ENTRY|Camera|Config")
	void SetFilmGrainEnabled(bool bEnabled) { bEnableFilmGrain = bEnabled; }

	UFUNCTION(BlueprintCallable, Category = "BLACK ENTRY|Camera|Config")
	void SetChromaticAberrationEnabled(bool bEnabled) { bEnableChromaticAberration = bEnabled; }

	UFUNCTION(BlueprintCallable, Category = "BLACK ENTRY|Camera|Config")
	void SetVignetteEnabled(bool bEnabled) { bEnableVignette = bEnabled; }

	UFUNCTION(BlueprintCallable, Category = "BLACK ENTRY|Camera|Config")
	void SetLensMaterialEnabled(bool bEnabled) { bEnableLensMaterial = bEnabled; }

	UFUNCTION(BlueprintCallable, Category = "BLACK ENTRY|Camera|Config")
	void SetFieldOfViewEnabled(bool bEnabled) { bEnableFieldOfView = bEnabled; }

	UFUNCTION(BlueprintCallable, Category = "BLACK ENTRY|Camera|Config")
	void SetMotionBlurEnabled(bool bEnabled) { bEnableMotionBlur = bEnabled; }

	UFUNCTION(BlueprintCallable, Category = "BLACK ENTRY|Camera|Config")
	void SetExposureControlEnabled(bool bEnabled) { bEnableExposureControl = bEnabled; }

	UFUNCTION(BlueprintCallable, Category = "BLACK ENTRY|Camera|Config")
	void SetLensMaterial(UMaterialInterface* InMaterial) { BodycamLensMaterial = InMaterial; }

protected:
	virtual bool ModifyCamera(float DeltaTime, struct FMinimalViewInfo& InOutPOV) override;
	virtual void ModifyPostProcess(float DeltaTime, float& PostProcessBlendWeight, struct FPostProcessSettings& PostProcessSettings) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Angles")
	EBlackEntryBodycamAngle CameraAngle = EBlackEntryBodycamAngle::ChestRig;

	/** Ultra-wide body-worn camera FOV (degrees). */
	UPROPERTY(EditAnywhere, Category = "Bodycam|Angles")
	float ChestRigFOV = 106.0f;

	/** Helmet / eye-level FOV (degrees). */
	UPROPERTY(EditAnywhere, Category = "Bodycam|Angles")
	float HelmetEyeFOV = 88.0f;

	/** Local camera offset (X=forward, Y=right, Z=up) applied in ChestRig mode. */
	UPROPERTY(EditAnywhere, Category = "Bodycam|Angles")
	FVector ChestRigLocalOffset = FVector(2.0f, 2.0f, -6.5f);

	/** Subtle upward pitch bias (degrees) characteristic of chest-mounted bodycams. */
	UPROPERTY(EditAnywhere, Category = "Bodycam|Angles")
	float ChestRigPitchBias = 3.2f;

	/** Subtle permanent cant (degrees) of a clipped tactical bodycam. */
	UPROPERTY(EditAnywhere, Category = "Bodycam|Angles")
	float ChestRigStaticRoll = -2.2f;

	UPROPERTY(EditAnywhere, Category = "Bodycam|Motion")
	float AimFOVReduction = 14.0f;

	UPROPERTY(EditAnywhere, Category = "Bodycam|Motion")
	float SprintFOVBonus = 4.0f;

	UPROPERTY(EditAnywhere, Category = "Bodycam|Motion")
	float CrouchFOVOffset = -2.0f;

	/** Vertical bob amplitude at walk speed, in cm. */
	UPROPERTY(EditAnywhere, Category = "Bodycam|Motion")
	float WalkBobAmplitudeZ = 2.0f;

	/** Lateral sway amplitude at walk speed, in cm. */
	UPROPERTY(EditAnywhere, Category = "Bodycam|Motion")
	float WalkBobAmplitudeY = 1.1f;

	UPROPERTY(EditAnywhere, Category = "Bodycam|Motion")
	float WalkBobRollDegrees = 0.65f;

	/** Extra pitch/roll punch applied on the frame a footfall lands. */
	UPROPERTY(EditAnywhere, Category = "Bodycam|Motion")
	float FootstepKickDegrees = 0.55f;

	UPROPERTY(EditAnywhere, Category = "Bodycam|Motion")
	float FootstepDipCm = 0.35f;

	UPROPERTY(EditAnywhere, Category = "Bodycam|Motion")
	float BreathingAmplitudeZ = 0.36f;

	/** Turn inertia roll per degree/second of look yaw velocity. */
	UPROPERTY(EditAnywhere, Category = "Bodycam|Inertia")
	float TurnRollPerDegPerSec = 0.012f;

	UPROPERTY(EditAnywhere, Category = "Bodycam|Inertia")
	float TurnPitchPerDegPerSec = 0.006f;

	/** Pitch response to forward acceleration, degrees per cm/s^2. */
	UPROPERTY(EditAnywhere, Category = "Bodycam|Inertia")
	float AccelPitchPerCmS2 = 0.0006f;

	UPROPERTY(EditAnywhere, Category = "Bodycam|Motion")
	float MinFOV = 60.0f;

	UPROPERTY(EditAnywhere, Category = "Bodycam|Motion")
	float MaxFOV = 115.0f;

	// --- Post process ownership --------------------------------------------------------

	UPROPERTY(EditAnywhere, Category = "Bodycam|PostProcess")
	bool bEnableBodycamPostProcess = true;

	UPROPERTY(EditAnywhere, Category = "Bodycam|PostProcess")
	bool bEnableFilmGrain = true;

	UPROPERTY(EditAnywhere, Category = "Bodycam|PostProcess")
	bool bEnableChromaticAberration = true;

	UPROPERTY(EditAnywhere, Category = "Bodycam|PostProcess")
	bool bEnableVignette = true;

	UPROPERTY(EditAnywhere, Category = "Bodycam|PostProcess")
	bool bEnableMotionBlur = true;

	/** Only enable when the level has no PostProcessVolume owning exposure. */
	UPROPERTY(EditAnywhere, Category = "Bodycam|PostProcess")
	bool bEnableExposureControl = false;

	UPROPERTY(EditAnywhere, Category = "Bodycam|PostProcess")
	bool bEnableLensMaterial = true;

	UPROPERTY(EditAnywhere, Category = "Bodycam|PostProcess")
	bool bEnableFieldOfView = true;

	UPROPERTY(EditAnywhere, Category = "Bodycam|PostProcess")
	float FilmGrainIntensity = 0.22f;

	UPROPERTY(EditAnywhere, Category = "Bodycam|PostProcess")
	float ChromaticAberrationIntensity = 0.52f;

	UPROPERTY(EditAnywhere, Category = "Bodycam|PostProcess")
	float VignetteIntensity = 0.44f;

	UPROPERTY(EditAnywhere, Category = "Bodycam|PostProcess")
	float MotionBlurAmount = 0.34f;

	UPROPERTY(EditAnywhere, Category = "Bodycam|PostProcess")
	float MotionBlurMax = 2.4f;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> BodycamLensMaterial;

private:
	FBlackEntryStrideState Stride;

	float TimeAccumulator = 0.0f;
	float CurrentFOV = 104.0f;
	FVector CurrentMountOffset = FVector::ZeroVector;
	float CurrentMountPitch = 0.0f;
	float CurrentMountRoll = 0.0f;

	float LandingDipOffset = 0.0f;
	float LandingDipVelocity = 0.0f;
	float SmoothedStrideRoll = 0.0f;
	float SmoothedStridePitch = 0.0f;

	float TurnInertiaRoll = 0.0f;
	float TurnInertiaPitch = 0.0f;

	/** Smoothed forward-acceleration lean. Persists across frames so it behaves as inertia, not a one-frame blip. */
	float SmoothedAccelPitch = 0.0f;

	FRotator RecoilOffset = FRotator::ZeroRotator;
	FRotator RecoilVelocity = FRotator::ZeroRotator;
};
