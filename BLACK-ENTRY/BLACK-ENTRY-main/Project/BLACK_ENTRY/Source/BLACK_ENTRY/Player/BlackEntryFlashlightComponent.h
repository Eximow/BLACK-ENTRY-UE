// Copyright BLACK ENTRY Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "BlackEntryFlashlightComponent.generated.h"

class USpotLightComponent;
class UPointLightComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnFlashlightToggled, bool, bIsOn);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnFlashlightBatteryChanged, float, BatteryPercent);

/**
 * Handheld tactical flashlight component with realistic beam falloff, subtle near-bounce fill,
 * rotational lag for physical weight, and controlled irregularity/battery hooks.
 */
UCLASS(ClassGroup = (BlackEntry), meta = (BlueprintSpawnableComponent))
class BLACK_ENTRY_API UBlackEntryFlashlightComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UBlackEntryFlashlightComponent();

	/** Toggles the flashlight on or off. */
	UFUNCTION(BlueprintCallable, Category = "BLACK ENTRY|Flashlight")
	void ToggleFlashlight();

	/** Explicitly sets flashlight active state. */
	UFUNCTION(BlueprintCallable, Category = "BLACK ENTRY|Flashlight")
	void SetFlashlightEnabled(bool bEnable);

	/** Returns true if the flashlight is currently emitting light. */
	UFUNCTION(BlueprintPure, Category = "BLACK ENTRY|Flashlight")
	bool IsFlashlightOn() const { return bIsOn; }

	/** Triggers a short environmental interference flicker (used by BLACKWOOD anomalies). */
	UFUNCTION(BlueprintCallable, Category = "BLACK ENTRY|Flashlight")
	void TriggerInterferenceFlicker(float DurationSeconds = 1.25f);

	/** Updates rotational lag against a target world rotation (typically camera rotation). */
	void UpdateSwayAndLag(float DeltaTime, const FRotator& TargetWorldRotation, float MovementSpeedRatio);

	UPROPERTY(BlueprintAssignable, Category = "BLACK ENTRY|Flashlight")
	FOnFlashlightToggled OnFlashlightToggled;

	UPROPERTY(BlueprintAssignable, Category = "BLACK ENTRY|Flashlight")
	FOnFlashlightBatteryChanged OnBatteryChanged;

protected:
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USpotLightComponent> MainBeam;

	/** Subtle close-range bounce fill so unlit rooms keep readable near-surface detail. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPointLightComponent> BounceFillLight;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flashlight|Light", meta = (ClampMin = 0.0f))
	float MainBeamIntensity = 22.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flashlight|Light", meta = (ClampMin = 0.0f))
	float BounceFillIntensity = 0.45f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flashlight|Light", meta = (ClampMin = 100.0f))
	float AttenuationRadius = 2600.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flashlight|Light", meta = (ClampMin = 1.0f, ClampMax = 80.0f))
	float InnerConeAngle = 14.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flashlight|Light", meta = (ClampMin = 5.0f, ClampMax = 85.0f))
	float OuterConeAngle = 36.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flashlight|Handling", meta = (ClampMin = 1.0f, ClampMax = 30.0f))
	float RotationLagSpeed = 12.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flashlight|Battery")
	bool bDrainBattery = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flashlight|Battery", meta = (ClampMin = 0.0f, ClampMax = 1.0f))
	float BatteryPercent = 1.0f;

	/** Minutes of continuous use before full drain when bDrainBattery is true. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flashlight|Battery", meta = (ClampMin = 0.5f))
	float BatteryLifeMinutes = 18.0f;

private:
	void ApplyLightVisuals(float FlickerScale);

	bool bIsOn = true;
	bool bHasInitializedLag = false;
	FRotator CurrentLagRotation = FRotator::ZeroRotator;
	float FlickerRemaining = 0.0f;
	float NoisePhase = 0.0f;
};
