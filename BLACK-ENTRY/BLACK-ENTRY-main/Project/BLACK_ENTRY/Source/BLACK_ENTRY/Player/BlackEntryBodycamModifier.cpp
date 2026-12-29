// Copyright BLACK ENTRY Studio. All Rights Reserved.

#include "Player/BlackEntryBodycamModifier.h"
#include "Engine/Scene.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

UBlackEntryBodycamModifier::UBlackEntryBodycamModifier()
{
	Priority = 128;
	CurrentMountOffset = ChestRigLocalOffset;
	CurrentMountPitch = ChestRigPitchBias;
	CurrentMountRoll = ChestRigStaticRoll;
	CurrentFOV = ChestRigFOV;

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> LensMat(
		TEXT("/Game/BLACK_ENTRY/Materials/M_Bodycam_Lens.M_Bodycam_Lens"));
	if (LensMat.Succeeded())
	{
		BodycamLensMaterial = LensMat.Object;
	}
}

namespace
{
	/**
	 * One damped spring axis, integrated with a bounded, sub-stepped semi-implicit Euler step.
	 *
	 * A single explicit step (v += (-k*x - c*v)*dt, then x += v*dt) is only stable while
	 * dt*c < 2. At the 5-10 Hz frame times this project hits under load, the recoil spring's
	 * c = 21 gives dt*c of 2.1 to 4.2, so it gained energy every frame instead of decaying:
	 * the POV pitch ran through 3281 degrees and then past 1e48, and the landing dip reached
	 * 187493 cm. Sub-stepping holds every step at or below 1/120 s, where both stability
	 * bounds hold with room to spare, and the semi-implicit ordering removes energy rather
	 * than adding it.
	 * ValueType is templated so the same helper accepts the float camera offsets and the
	 * double-precision FRotator components.
	 */
	template <typename ValueType>
	void StepDampedSpring(ValueType& Offset, ValueType& Velocity, float Stiffness, float Damping, float DeltaTime)
	{
		const float SafeDeltaTime = FMath::Clamp(DeltaTime, 0.0f, 0.1f);
		const int32 NumSubSteps = FMath::Clamp(FMath::CeilToInt(SafeDeltaTime * 120.0f), 1, 16);
		const float SubStep = SafeDeltaTime / static_cast<float>(NumSubSteps);

		for (int32 StepIndex = 0; StepIndex < NumSubSteps; ++StepIndex)
		{
			Velocity += (-Stiffness * Offset - Damping * Velocity) * SubStep;
			Offset += Velocity * SubStep;
		}
	}
}

void UBlackEntryBodycamModifier::UpdateStrideState(const FBlackEntryStrideState& InStride)
{
	Stride = InStride;
}

void UBlackEntryBodycamModifier::AddRecoilImpulse(float PitchKick, float YawKick, float RollKick)
{
	RecoilVelocity.Pitch += PitchKick;
	RecoilVelocity.Yaw += YawKick;
	RecoilVelocity.Roll += RollKick;
}

void UBlackEntryBodycamModifier::NotifyLanded(float ImpactSpeed)
{
	const float Normalized = FMath::Clamp(FMath::Abs(ImpactSpeed) / 700.0f, 0.1f, 1.0f);
	LandingDipVelocity -= 48.0f * Normalized;
}

void UBlackEntryBodycamModifier::ToggleCameraAngle()
{
	CameraAngle = (CameraAngle == EBlackEntryBodycamAngle::ChestRig)
		? EBlackEntryBodycamAngle::HelmetEye
		: EBlackEntryBodycamAngle::ChestRig;
}

bool UBlackEntryBodycamModifier::ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV)
{
	TimeAccumulator += DeltaTime;

	// Everything positional below is fed by the single authoritative stride sample, so the camera
	// bob, the weapon bob and the footstep events are perfectly phase-locked.
	const float MoveRatio = Stride.bGrounded ? FMath::Clamp(Stride.NormalizedSpeed, 0.0f, 1.9f) : 0.0f;
	const float MotionScale = FMath::Min(MoveRatio, 1.35f);

	// Spring-damper for landing dip, with a hard rail so the camera offset can never leave a
	// humanly plausible absorb range regardless of the impact speed or frame time.
	StepDampedSpring(LandingDipOffset, LandingDipVelocity, 115.0f, 15.0f, DeltaTime);
	LandingDipOffset = FMath::Clamp(LandingDipOffset, -14.0f, 14.0f);
	LandingDipVelocity = FMath::Clamp(LandingDipVelocity, -300.0f, 300.0f);

	// Spring-damper for firearm recoil kick
	StepDampedSpring(RecoilOffset.Pitch, RecoilVelocity.Pitch, 195.0f, 21.0f, DeltaTime);
	StepDampedSpring(RecoilOffset.Yaw, RecoilVelocity.Yaw, 195.0f, 21.0f, DeltaTime);
	StepDampedSpring(RecoilOffset.Roll, RecoilVelocity.Roll, 195.0f, 21.0f, DeltaTime);
	RecoilOffset.Pitch = FMath::Clamp<double>(RecoilOffset.Pitch, -12.0, 12.0);
	RecoilOffset.Yaw = FMath::Clamp<double>(RecoilOffset.Yaw, -12.0, 12.0);
	RecoilOffset.Roll = FMath::Clamp<double>(RecoilOffset.Roll, -12.0, 12.0);

	// Turn-lag inertia: angular velocity in deg/s, not raw mouse deltas, so it is frame-rate independent.
	const float TargetTurnRoll = FMath::Clamp(-Stride.AngularYawSpeed * TurnRollPerDegPerSec, -3.8f, 3.8f);
	const float TargetTurnPitch = FMath::Clamp(Stride.AngularPitchSpeed * TurnPitchPerDegPerSec, -2.0f, 2.0f);
	TurnInertiaRoll = FMath::FInterpTo(TurnInertiaRoll, TargetTurnRoll, DeltaTime, 11.0f);
	TurnInertiaPitch = FMath::FInterpTo(TurnInertiaPitch, TargetTurnPitch, DeltaTime, 11.0f);

	// Acceleration / deceleration response (lean back when accelerating, settle when braking).
	const float TargetAccelPitch = FMath::Clamp(-Stride.ForwardAccelCm * AccelPitchPerCmS2, -1.2f, 1.2f);
	SmoothedAccelPitch = FMath::FInterpTo(SmoothedAccelPitch, TargetAccelPitch, DeltaTime, 6.0f);
	const float AccelPitch = SmoothedAccelPitch;

	// Breathing + micro organic rig tremor + stride bob (single phase source)
	const float AimScale = Stride.bAiming ? 0.45f : 1.0f;
	const float IdleBlend = FMath::Clamp(1.0f - MoveRatio * 1.4f, 0.0f, 1.0f);
	const float TremorRoll = (FMath::Sin(TimeAccumulator * 3.1f) * 0.14f + FMath::Cos(TimeAccumulator * 5.7f) * 0.08f) * AimScale * IdleBlend;
	const float BreathZ = FMath::Sin(TimeAccumulator * 1.7f) * BreathingAmplitudeZ * AimScale * IdleBlend;

	// BobZ is normalized so its minimum coincides with a footfall -> the dip lines up with the step.
	const float StrideZ = Stride.BobZ * WalkBobAmplitudeZ * MotionScale * AimScale;
	const float StrideY = Stride.SwayY * WalkBobAmplitudeY * MotionScale * AimScale;
	const float TargetStrideRoll = Stride.SwayY * WalkBobRollDegrees * MotionScale * AimScale;
	const float TargetStridePitch = Stride.PhaseCos * 0.35f * MotionScale * AimScale;

	const float FootstepKick = Stride.StepImpulse * AimScale;

	SmoothedStrideRoll = FMath::FInterpTo(SmoothedStrideRoll, TargetStrideRoll, DeltaTime, 10.0f);
	SmoothedStridePitch = FMath::FInterpTo(SmoothedStridePitch, TargetStridePitch, DeltaTime, 10.0f);

	const bool bChest = (CameraAngle == EBlackEntryBodycamAngle::ChestRig);
	const FVector TargetMountOffset = bChest ? ChestRigLocalOffset : FVector::ZeroVector;
	const float TargetMountPitch = bChest ? ChestRigPitchBias : 0.0f;
	const float TargetMountRoll = bChest ? ChestRigStaticRoll : 0.0f;

	CurrentMountOffset = FMath::VInterpTo(CurrentMountOffset, TargetMountOffset, DeltaTime, 8.5f);
	CurrentMountPitch = FMath::FInterpTo(CurrentMountPitch, TargetMountPitch, DeltaTime, 8.5f);
	CurrentMountRoll = FMath::FInterpTo(CurrentMountRoll, TargetMountRoll, DeltaTime, 8.5f);

	const FRotator ViewYawRot(0.0f, InOutPOV.Rotation.Yaw, 0.0f);
	const FVector WorldMountOffset = ViewYawRot.RotateVector(CurrentMountOffset);
	const FVector WorldSway = ViewYawRot.RotateVector(FVector(0.0f, StrideY, 0.0f));

	InOutPOV.Location += WorldMountOffset + WorldSway
		+ FVector(0.0f, 0.0f, BreathZ + StrideZ - FootstepDipCm * FootstepKick + LandingDipOffset);

	InOutPOV.Rotation.Pitch += CurrentMountPitch + SmoothedStridePitch + TurnInertiaPitch + AccelPitch
		+ RecoilOffset.Pitch - FootstepKickDegrees * FootstepKick;
	InOutPOV.Rotation.Yaw += RecoilOffset.Yaw;
	InOutPOV.Rotation.Roll += CurrentMountRoll + SmoothedStrideRoll + TurnInertiaRoll + TremorRoll + RecoilOffset.Roll;

	if (bEnableFieldOfView)
	{
		const float BaseAngleFOV = bChest ? ChestRigFOV : HelmetEyeFOV;
		const float TargetFOV = BaseAngleFOV
			+ (Stride.bSprinting ? SprintFOVBonus : 0.0f)
			+ (Stride.bCrouching ? CrouchFOVOffset : 0.0f)
			- (Stride.bAiming ? AimFOVReduction : 0.0f);
		CurrentFOV = FMath::FInterpTo(CurrentFOV, TargetFOV, DeltaTime, 8.0f);
		InOutPOV.FOV = FMath::Clamp(CurrentFOV, MinFOV, MaxFOV);
	}

	// The base implementation is what advances this modifier's Alpha and what hands
	// ModifyPostProcess to the camera's cached post-process blend list. Without this call the
	// engine never applies the bodycam grade at all: grain, chromatic aberration, vignette,
	// motion blur and the lens material (fisheye + sharpen) are all silently dropped.
	Super::ModifyCamera(DeltaTime, InOutPOV);

	return false;
}

void UBlackEntryBodycamModifier::ModifyPostProcess(float DeltaTime, float& PostProcessBlendWeight, FPostProcessSettings& PostProcessSettings)
{
	// Ownership rule: this modifier is the ONLY writer of lens character (grain, fringe, vignette,
	// motion blur, lens material). Exposure is left to the level's PostProcessVolume unless the
	// project explicitly opts in, so the environmental lighting setup is preserved.
	if (!bEnableBodycamPostProcess)
	{
		return;
	}

	// The engine discards this settings block unless the weight is above zero (see
	// UCameraModifier::ModifyCamera), so the weight is what actually switches the grade on.
	PostProcessBlendWeight = FMath::Max(PostProcessBlendWeight, Alpha);

	if (bEnableFilmGrain)
	{
		PostProcessSettings.bOverride_FilmGrainIntensity = true;
		PostProcessSettings.FilmGrainIntensity = FilmGrainIntensity;
	}

	if (bEnableChromaticAberration)
	{
		PostProcessSettings.bOverride_SceneFringeIntensity = true;
		PostProcessSettings.SceneFringeIntensity = ChromaticAberrationIntensity;
	}

	if (bEnableVignette)
	{
		PostProcessSettings.bOverride_VignetteIntensity = true;
		PostProcessSettings.VignetteIntensity = VignetteIntensity;
	}

	if (bEnableMotionBlur)
	{
		PostProcessSettings.bOverride_MotionBlurAmount = true;
		PostProcessSettings.MotionBlurAmount = MotionBlurAmount;
		PostProcessSettings.bOverride_MotionBlurMax = true;
		PostProcessSettings.MotionBlurMax = MotionBlurMax;
	}

	if (bEnableExposureControl)
	{
		PostProcessSettings.bOverride_AutoExposureMethod = true;
		PostProcessSettings.AutoExposureMethod = AEM_Histogram;
		PostProcessSettings.bOverride_AutoExposureMinBrightness = true;
		PostProcessSettings.AutoExposureMinBrightness = 0.09f;
		PostProcessSettings.bOverride_AutoExposureMaxBrightness = true;
		PostProcessSettings.AutoExposureMaxBrightness = 3.2f;
		PostProcessSettings.bOverride_AutoExposureSpeedUp = true;
		PostProcessSettings.AutoExposureSpeedUp = 3.6f;
		PostProcessSettings.bOverride_AutoExposureSpeedDown = true;
		PostProcessSettings.AutoExposureSpeedDown = 0.85f;
	}

	// A runtime-created modifier can miss the constructor-time asset finder; resolve once here so
	// the lens geometry pass (fisheye + sharpen) can never silently drop out of the grade.
	if (bEnableLensMaterial && !BodycamLensMaterial)
	{
		BodycamLensMaterial = LoadObject<UMaterialInterface>(
			nullptr, TEXT("/Game/BLACK_ENTRY/Materials/M_Bodycam_Lens.M_Bodycam_Lens"));
	}

	if (bEnableLensMaterial && BodycamLensMaterial)
	{
		// Insert once only: never append a duplicate blendable every frame.
		bool bAlreadyPresent = false;
		for (const FWeightedBlendable& Existing : PostProcessSettings.WeightedBlendables.Array)
		{
			if (Existing.Object == BodycamLensMaterial)
			{
				bAlreadyPresent = true;
				break;
			}
		}

		if (!bAlreadyPresent)
		{
			const float LensWeight = (CameraAngle == EBlackEntryBodycamAngle::ChestRig) ? 1.0f : 0.32f;
			PostProcessSettings.WeightedBlendables.Array.Add(FWeightedBlendable(LensWeight, BodycamLensMaterial));
		}
	}
}
