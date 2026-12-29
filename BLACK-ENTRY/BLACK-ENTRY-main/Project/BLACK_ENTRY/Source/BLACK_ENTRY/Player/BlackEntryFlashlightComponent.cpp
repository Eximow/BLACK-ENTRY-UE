// Copyright BLACK ENTRY Studio. All Rights Reserved.

#include "Player/BlackEntryFlashlightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/PointLightComponent.h"

UBlackEntryFlashlightComponent::UBlackEntryFlashlightComponent()
{
	PrimaryComponentTick.bCanEverTick = true;

	MainBeam = CreateDefaultSubobject<USpotLightComponent>(TEXT("MainBeam"));
	MainBeam->SetupAttachment(this);
	MainBeam->SetIntensityUnits(ELightUnits::Lumens);
	MainBeam->SetLightColor(FLinearColor(0.96f, 0.94f, 0.88f));
	MainBeam->Intensity = MainBeamIntensity;
	MainBeam->AttenuationRadius = AttenuationRadius;
	MainBeam->InnerConeAngle = InnerConeAngle;
	MainBeam->OuterConeAngle = OuterConeAngle;
	MainBeam->SourceRadius = 2.2f;
	MainBeam->VolumetricScatteringIntensity = 0.65f;
	MainBeam->CastShadows = true;

	BounceFillLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("BounceFillLight"));
	BounceFillLight->SetupAttachment(this);
	BounceFillLight->SetRelativeLocation(FVector(85.0f, 0.0f, 0.0f));
	BounceFillLight->SetIntensityUnits(ELightUnits::Lumens);
	BounceFillLight->SetLightColor(FLinearColor(0.88f, 0.90f, 0.95f));
	BounceFillLight->Intensity = BounceFillIntensity;
	BounceFillLight->AttenuationRadius = 420.0f;
	BounceFillLight->CastShadows = false;
	BounceFillLight->VolumetricScatteringIntensity = 0.0f;
}

void UBlackEntryFlashlightComponent::BeginPlay()
{
	Super::BeginPlay();

	MainBeam->AttenuationRadius = AttenuationRadius;
	MainBeam->InnerConeAngle = InnerConeAngle;
	MainBeam->OuterConeAngle = OuterConeAngle;
	ApplyLightVisuals(1.0f);
}

void UBlackEntryFlashlightComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (!bIsOn)
	{
		return;
	}

	if (bDrainBattery && BatteryPercent > 0.0f)
	{
		const float DrainPerSec = 1.0f / FMath::Max(30.0f, BatteryLifeMinutes * 60.0f);
		BatteryPercent = FMath::Max(0.0f, BatteryPercent - DrainPerSec * DeltaTime);
		OnBatteryChanged.Broadcast(BatteryPercent);

		if (BatteryPercent <= 0.0f)
		{
			SetFlashlightEnabled(false);
			return;
		}
	}

	float FlickerScale = 1.0f;
	NoisePhase += DeltaTime;

	// Subtle filament micro-variation even when healthy
	const float SubtlePulse = 0.97f + 0.03f * FMath::Sin(NoisePhase * 7.3f);
	FlickerScale *= SubtlePulse;

	if (FlickerRemaining > 0.0f)
	{
		FlickerRemaining = FMath::Max(0.0f, FlickerRemaining - DeltaTime);
		const float FastWave = FMath::Sin(NoisePhase * 47.0f) * FMath::Cos(NoisePhase * 23.0f);
		FlickerScale *= (FastWave > -0.15f) ? FMath::Lerp(0.35f, 1.0f, (FastWave + 1.0f) * 0.5f) : 0.04f;
	}
	else if (bDrainBattery && BatteryPercent < 0.15f)
	{
		const float LowBatteryWave = FMath::Sin(NoisePhase * 29.0f);
		FlickerScale *= (LowBatteryWave > -0.4f) ? 0.75f : 0.12f;
	}

	ApplyLightVisuals(FlickerScale);
}

void UBlackEntryFlashlightComponent::ToggleFlashlight()
{
	SetFlashlightEnabled(!bIsOn);
}

void UBlackEntryFlashlightComponent::SetFlashlightEnabled(bool bEnable)
{
	if (bEnable && bDrainBattery && BatteryPercent <= 0.0f)
	{
		bEnable = false;
	}

	if (bIsOn == bEnable)
	{
		return;
	}

	bIsOn = bEnable;
	ApplyLightVisuals(1.0f);
	OnFlashlightToggled.Broadcast(bIsOn);
}

void UBlackEntryFlashlightComponent::TriggerInterferenceFlicker(float DurationSeconds)
{
	FlickerRemaining = FMath::Max(FlickerRemaining, DurationSeconds);
}

void UBlackEntryFlashlightComponent::UpdateSwayAndLag(float DeltaTime, const FRotator& TargetWorldRotation, float MovementSpeedRatio)
{
	if (!bHasInitializedLag)
	{
		CurrentLagRotation = TargetWorldRotation;
		bHasInitializedLag = true;
	}
	else
	{
		CurrentLagRotation = FMath::RInterpTo(CurrentLagRotation, TargetWorldRotation, DeltaTime, RotationLagSpeed);
	}

	// Subtle walk sway on the held light so the beam feels physically carried
	const float WalkBobPitch = FMath::Sin(NoisePhase * 7.5f) * 0.65f * MovementSpeedRatio;
	const float WalkBobYaw = FMath::Cos(NoisePhase * 3.75f) * 0.55f * MovementSpeedRatio;

	FRotator FinalRot = CurrentLagRotation;
	FinalRot.Pitch += WalkBobPitch;
	FinalRot.Yaw += WalkBobYaw;

	SetWorldRotation(FinalRot);
}

void UBlackEntryFlashlightComponent::ApplyLightVisuals(float FlickerScale)
{
	const float ActiveScale = bIsOn ? FMath::Clamp(FlickerScale, 0.0f, 1.2f) : 0.0f;
	MainBeam->SetIntensity(MainBeamIntensity * ActiveScale);
	BounceFillLight->SetIntensity(BounceFillIntensity * ActiveScale);
	MainBeam->SetVisibility(bIsOn);
	BounceFillLight->SetVisibility(bIsOn);
}
