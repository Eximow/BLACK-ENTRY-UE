// Copyright BLACK ENTRY Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "BlackEntryLocomotionTypes.generated.h"

/**
 * Single authoritative locomotion sample produced once per frame by ABlackEntryPlayerCharacter.
 *
 * Camera bob, weapon sway, upper-body response and footstep events all read THIS struct so they
 * can never drift apart (previously the camera ran its own sine phase, the weapon accumulated an
 * unused WalkPhase, and footsteps used a third distance accumulator).
 *
 * Phase convention:
 *   - One full cycle (0..2PI) == two steps.
 *   - A footfall happens at Phase == 0 and Phase == PI.
 *   - BobZ is normalized so that its minimum (-1) coincides with a footfall.
 */
USTRUCT(BlueprintType)
struct BLACK_ENTRY_API FBlackEntryStrideState
{
	GENERATED_BODY()

	/** Continuous gait phase, 0..2PI (wraps). */
	UPROPERTY(BlueprintReadOnly, Category = "BlackEntry|Locomotion")
	float Phase = 0.0f;

	/** Vertical body offset, -1..1. Minimum coincides with a footfall. */
	UPROPERTY(BlueprintReadOnly, Category = "BlackEntry|Locomotion")
	float BobZ = 0.0f;

	/** Lateral body sway, -1..1, one cycle per gait cycle. */
	UPROPERTY(BlueprintReadOnly, Category = "BlackEntry|Locomotion")
	float SwayY = 0.0f;

	/** Sine of Phase (cached so consumers do not recompute). */
	UPROPERTY(BlueprintReadOnly, Category = "BlackEntry|Locomotion")
	float PhaseSin = 0.0f;

	/** Cosine of Phase (cached). */
	UPROPERTY(BlueprintReadOnly, Category = "BlackEntry|Locomotion")
	float PhaseCos = 1.0f;

	/** Horizontal speed in cm/s. */
	UPROPERTY(BlueprintReadOnly, Category = "BlackEntry|Locomotion")
	float SpeedCmPerSec = 0.0f;

	/** Speed divided by the character's walk speed, clamped 0..2. */
	UPROPERTY(BlueprintReadOnly, Category = "BlackEntry|Locomotion")
	float NormalizedSpeed = 0.0f;

	/** Distance covered by one full gait cycle (two steps), in cm. */
	UPROPERTY(BlueprintReadOnly, Category = "BlackEntry|Locomotion")
	float CycleLengthCm = 240.0f;

	/** 1 on the frame a footfall occurred, then decays exponentially. */
	UPROPERTY(BlueprintReadOnly, Category = "BlackEntry|Locomotion")
	float StepImpulse = 0.0f;

	/** True on the frame a footfall occurred (single-frame latch). */
	UPROPERTY(BlueprintReadOnly, Category = "BlackEntry|Locomotion")
	bool bFootfallThisFrame = false;

	/** Which foot landed on the most recent footfall. */
	UPROPERTY(BlueprintReadOnly, Category = "BlackEntry|Locomotion")
	bool bLeftFoot = true;

	/** Controller yaw angular velocity in degrees/second (smoothed). */
	UPROPERTY(BlueprintReadOnly, Category = "BlackEntry|Locomotion")
	float AngularYawSpeed = 0.0f;

	/** Controller pitch angular velocity in degrees/second (smoothed). */
	UPROPERTY(BlueprintReadOnly, Category = "BlackEntry|Locomotion")
	float AngularPitchSpeed = 0.0f;

	/** Signed local forward acceleration, cm/s^2 (smoothed). */
	UPROPERTY(BlueprintReadOnly, Category = "BlackEntry|Locomotion")
	float ForwardAccelCm = 0.0f;

	/** Signed local lateral velocity, -1..1 (right positive). */
	UPROPERTY(BlueprintReadOnly, Category = "BlackEntry|Locomotion")
	float LateralInput = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "BlackEntry|Locomotion")
	bool bGrounded = true;

	UPROPERTY(BlueprintReadOnly, Category = "BlackEntry|Locomotion")
	bool bSprinting = false;

	UPROPERTY(BlueprintReadOnly, Category = "BlackEntry|Locomotion")
	bool bCrouching = false;

	UPROPERTY(BlueprintReadOnly, Category = "BlackEntry|Locomotion")
	bool bAiming = false;

	void Reset()
	{
		Phase = 0.0f;
		BobZ = 0.0f;
		SwayY = 0.0f;
		PhaseSin = 0.0f;
		PhaseCos = 1.0f;
		SpeedCmPerSec = 0.0f;
		NormalizedSpeed = 0.0f;
		StepImpulse = 0.0f;
		bFootfallThisFrame = false;
		AngularYawSpeed = 0.0f;
		AngularPitchSpeed = 0.0f;
		ForwardAccelCm = 0.0f;
		LateralInput = 0.0f;
	}
};
