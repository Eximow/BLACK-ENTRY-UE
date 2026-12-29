// Copyright Epic Games, Inc. All Rights Reserved.
// BlackEntry - Sample scene environment & lighting rig.

#include "BlackEntryEnvironment.h"

#include "UObject/ConstructorHelpers.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/EngineTypes.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"

ABlackEntryEnvironment::ABlackEntryEnvironment()
{
	PrimaryActorTick.bCanEverTick = false;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	// Native components keep this actor self-contained and avoid child-actor
	// creation timing differences between editor construction and PIE.
	SkyAtmosphere = CreateDefaultSubobject<USkyAtmosphereComponent>(TEXT("SkyAtmosphere"));
	SkyAtmosphere->SetupAttachment(Root);

	Sun = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Sun"));
	Sun->SetupAttachment(Root);
	Sun->SetMobility(EComponentMobility::Movable);

	SkyLight = CreateDefaultSubobject<USkyLightComponent>(TEXT("SkyLight"));
	SkyLight->SetupAttachment(Root);
	SkyLight->SetMobility(EComponentMobility::Movable);

	Fog = CreateDefaultSubobject<UExponentialHeightFogComponent>(TEXT("Fog"));
	Fog->SetupAttachment(Root);

	Clouds = CreateDefaultSubobject<UVolumetricCloudComponent>(TEXT("Clouds"));
	Clouds->SetupAttachment(Root);

	// Use engine content for the sample ground. If an engine installation does
	// not contain the plane mesh, leave a visible, non-colliding ground component
	// so the component setup can still be diagnosed in the editor.
	Ground = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Ground"));
	Ground->SetupAttachment(Root);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> PlaneMesh(
		TEXT("/Engine/BasicShapes/Plane.Plane"));
	if (PlaneMesh.Succeeded())
	{
		Ground->SetStaticMesh(PlaneMesh.Object);
		Ground->SetMobility(EComponentMobility::Movable);
		Ground->SetRelativeScale3D(FVector(1000.f, 1000.f, 1.f));
		Ground->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Ground->SetCollisionResponseToAllChannels(ECR_Block);
	}
	else
	{
		Ground->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}

	// The cloud component has its own default when this optional engine asset is
	// unavailable. Keep the rest of the procedural environment usable in that case.
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> CloudMaterial(
		TEXT("/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst.m_SimpleVolumetricCloud_Inst"));
	if (CloudMaterial.Succeeded())
	{
		Clouds->SetMaterial(CloudMaterial.Object);
	}
}

void ABlackEntryEnvironment::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ConfigureEnvironment();
}

void ABlackEntryEnvironment::BeginPlay()
{
	Super::BeginPlay();
	ConfigureEnvironment();
}

void ABlackEntryEnvironment::ConfigureEnvironment()
{
	if (Sun)
	{
		Sun->SetRelativeRotation(SunRotation);
		Sun->SetIntensity(SunIntensity);
		Sun->SetLightColor(FLinearColor(1.f, 0.96f, 0.88f), false);
		Sun->SetCastShadows(true);
		Sun->CastDynamicShadows = true;
		Sun->CastStaticShadows = true;
		Sun->SetCastRaytracedShadows(ECastRayTracedShadow::Enabled);
		Sun->SetUseRayTracedDistanceFieldShadows(true);
		Sun->SetDynamicShadowDistanceMovableLight(10000.f);
		Sun->SetShadowAmount(1.0f);
		Sun->SetVolumetricScatteringIntensity(2.0f);
		Sun->SetAtmosphereSunLight(true);
		Sun->SetAtmosphereSunLightIndex(0);
		Sun->SetLightSourceAngle(0.5f);
	}

	if (SkyLight)
	{
		SkyLight->SourceType = SLS_CapturedScene;
		SkyLight->SetRealTimeCaptureEnabled(true);
		SkyLight->bCaptureEmissiveOnly = false;
		SkyLight->bLowerHemisphereIsBlack = false;
		SkyLight->SkyDistanceThreshold = 150000.f;
		SkyLight->SetIntensity(1.0f);
		SkyLight->SetVolumetricScatteringIntensity(1.0f);
		SkyLight->SetCastShadows(true);
	}

	if (Fog)
	{
		Fog->SetFogDensity(FogDensity);
		Fog->SetFogHeightFalloff(0.12f);
		Fog->SetFogInscatteringColor(FLinearColor(0.55f, 0.66f, 0.80f));
		Fog->SetVolumetricFog(true);
		Fog->SetVolumetricFogExtinctionScale(0.25f);
		Fog->SetVolumetricFogStartDistance(200.f);
		Fog->SetVolumetricFogDistance(12000.f);
		Fog->SetStartDistance(0.f);
		Fog->SetEndDistance(100000.f);
	}

	if (Clouds)
	{
		Clouds->SetVisibility(bEnableVolumetricClouds);
		Clouds->SetLayerBottomAltitude(2.0f);
		Clouds->SetLayerHeight(2.0f);
	}
}
