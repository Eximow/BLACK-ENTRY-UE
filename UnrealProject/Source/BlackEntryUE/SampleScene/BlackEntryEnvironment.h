// Copyright Epic Games, Inc. All Rights Reserved.
// BlackEntry - Sample scene environment & lighting rig.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BlackEntryEnvironment.generated.h"

class UDirectionalLightComponent;
class UExponentialHeightFogComponent;
class USkyAtmosphereComponent;
class USkyLightComponent;
class UStaticMeshComponent;
class USceneComponent;
class UVolumetricCloudComponent;

/**
 * A self-contained sample environment for the first BLACK-ENTRY migration stage.
 *
 * Place this actor in a level, or let ABlackEntryGameMode spawn it automatically
 * in a blank level. It creates the engine's native rendering components directly:
 *
 *   - Sky Atmosphere and a sun Directional Light
 *   - Virtual Shadow Maps and a ray-traced sun shadow request; hardware support
 *     depends on the project and target hardware settings
 *   - Sky Light with real-time capture for image-based ambient lighting
 *   - Exponential Height Fog with volumetric fog
 *   - Volumetric Clouds using the engine's default cloud material when available
 *   - A large collidable ground plane using the engine plane mesh
 *
 * Lumen global illumination and reflections are configured in DefaultEngine.ini.
 * No project-specific binary map or asset is required for this sample scene.
 */
UCLASS(Blueprintable)
class BLACKENTRYUE_API ABlackEntryEnvironment : public AActor
{
	GENERATED_BODY()

public:
	ABlackEntryEnvironment();

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

	/** Apply the editable sample settings to the native components. */
	void ConfigureEnvironment();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Environment")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Environment")
	TObjectPtr<USkyAtmosphereComponent> SkyAtmosphere;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Environment")
	TObjectPtr<UDirectionalLightComponent> Sun;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Environment")
	TObjectPtr<USkyLightComponent> SkyLight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Environment")
	TObjectPtr<UExponentialHeightFogComponent> Fog;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Environment")
	TObjectPtr<UVolumetricCloudComponent> Clouds;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Environment")
	TObjectPtr<UStaticMeshComponent> Ground;

	/** Direction of the sun in world space. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Environment|Lighting")
	FRotator SunRotation = FRotator(-52.f, 35.f, 0.f);

	/** Sun brightness; tune with the sky atmosphere and exposure settings. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Environment|Lighting", meta = (ClampMin = "0.0"))
	float SunIntensity = 5.0f;

	/** Global density of the exponential height fog. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Environment|Fog", meta = (ClampMin = "0.0", ClampMax = "0.05"))
	float FogDensity = 0.002f;

	/** Enable the engine's volumetric cloud layer. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Environment|Clouds")
	bool bEnableVolumetricClouds = true;
};
