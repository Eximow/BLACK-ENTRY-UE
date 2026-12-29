// Copyright Epic Games, Inc. All Rights Reserved.

#include "Station/BlackEntryStation.h"

#include "BlackEntryInteractiveActor.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/EngineTypes.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "UObject/ConstructorHelpers.h"

ABlackEntryStation::ABlackEntryStation()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (Cube.Succeeded())
	{
		CubeMesh = Cube.Object;
	}
}

void ABlackEntryStation::BeginPlay()
{
	Super::BeginPlay();
	if (bBuilt || !CubeMesh)
	{
		return;
	}
	bBuilt = true;

	// The layout is deliberately a greybox. It is not a replacement for the
	// original authored police-station map or its production assets.
	AddRoom(TEXT("Reception"), FVector(0.f, 0.f, 0.f), FVector(8000.f, 6000.f, 300.f));
	AddRoom(TEXT("MainOffice"), FVector(14000.f, 0.f, 0.f), FVector(8000.f, 6000.f, 300.f));
	AddRoom(TEXT("PersonalOffice"), FVector(-14000.f, 0.f, 0.f), FVector(8000.f, 6000.f, 300.f));
	AddRoom(TEXT("Restroom"), FVector(-14000.f, 10000.f, 0.f), FVector(6000.f, 5000.f, 300.f));
	AddRoom(TEXT("Storage"), FVector(0.f, 10000.f, 0.f), FVector(6000.f, 5000.f, 300.f));
	AddRoom(TEXT("EvidenceStorage"), FVector(14000.f, 10000.f, 0.f), FVector(6000.f, 5000.f, 300.f));
	AddRoom(TEXT("Interview"), FVector(0.f, 18000.f, 0.f), FVector(6000.f, 5000.f, 300.f));
	AddBox(TEXT("CentralCorridorFloor"), FVector(0.f, 7500.f, -100.f), FVector(36000.f, 21000.f, 200.f));

	AddRoomLight(TEXT("ReceptionLight"), FVector(0.f, 0.f, 250.f));
	AddRoomLight(TEXT("MainOfficeLight"), FVector(14000.f, 0.f, 250.f));
	AddRoomLight(TEXT("PersonalOfficeLight"), FVector(-14000.f, 0.f, 250.f));
	AddRoomLight(TEXT("RestroomLight"), FVector(-14000.f, 10000.f, 250.f));
	AddRoomLight(TEXT("StorageLight"), FVector(0.f, 10000.f, 250.f));
	AddRoomLight(TEXT("EvidenceLight"), FVector(14000.f, 10000.f, 250.f));
	AddRoomLight(TEXT("InterviewLight"), FVector(0.f, 18000.f, 250.f));

	// Personal office furnishings requested by the brief.
	AddBox(TEXT("PersonalOffice_Desk"), FVector(-14000.f, 0.f, 75.f), FVector(2400.f, 1200.f, 150.f));
	AddBox(TEXT("PersonalOffice_Computer"), FVector(-14000.f, -300.f, 350.f), FVector(700.f, 400.f, 500.f));
	AddBox(TEXT("PersonalOffice_Chair"), FVector(-14000.f, 1400.f, 60.f), FVector(1000.f, 1000.f, 120.f));
	AddInteractiveProp(TEXT("PersonalOffice_Phone"), FVector(-13000.f, -400.f, 200.f),
		FVector(500.f, 350.f, 180.f), NSLOCTEXT("BlackEntry", "PhonePrompt", "Answer telephone [E]"), FName(TEXT("Phone")));

	AddBox(TEXT("Reception_Desk"), FVector(0.f, 0.f, 75.f), FVector(2400.f, 1000.f, 150.f));
	AddInteractiveProp(TEXT("MainOffice_Console"), FVector(14000.f, 0.f, 200.f),
		FVector(600.f, 400.f, 400.f), NSLOCTEXT("BlackEntry", "ConsolePrompt", "Inspect console [E]"), FName(TEXT("MainOfficeConsole")));
	AddBox(TEXT("Restroom_Sink"), FVector(-14000.f, 10000.f, 100.f), FVector(1200.f, 600.f, 200.f));
	AddBox(TEXT("Storage_Shelf"), FVector(0.f, 10000.f, 150.f), FVector(2400.f, 800.f, 300.f));
	AddBox(TEXT("Evidence_Cabinet"), FVector(14000.f, 10000.f, 150.f), FVector(1600.f, 800.f, 300.f));
	AddBox(TEXT("Interview_Table"), FVector(0.f, 18000.f, 75.f), FVector(2200.f, 1000.f, 150.f));
}

UStaticMeshComponent* ABlackEntryStation::AddBox(const FString& Name, const FVector& Location, const FVector& Size)
{
	if (!CubeMesh || !RootComponent)
	{
		return nullptr;
	}

	UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(this, FName(*Name), RF_Transient);
	if (!Mesh)
	{
		return nullptr;
	}
	Mesh->RegisterComponent();
	Mesh->AttachToComponent(RootComponent, FAttachmentTransformRules::KeepRelativeTransform);
	Mesh->SetStaticMesh(CubeMesh);
	Mesh->SetRelativeLocation(Location);
	Mesh->SetRelativeScale3D(Size / 100.f);
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Mesh->SetCollisionProfileName(TEXT("BlockAll"));
	return Mesh;
}

void ABlackEntryStation::AddRoom(const FString& Name, const FVector& Center, const FVector& Size)
{
	const float HalfWidth = Size.X * 0.5f;
	const float HalfDepth = Size.Y * 0.5f;
	const float Height = Size.Z;
	const float WallThickness = 200.f;
	const float DoorWidth = FMath::Min(1800.f, Size.X * 0.35f);
	const float DoorHeight = FMath::Min(220.f, Height * 0.75f);
	const float SegmentWidth = (Size.X - DoorWidth) * 0.5f;
	const float FrontY = Center.Y - HalfDepth;

	AddBox(Name + TEXT("_Floor"), Center + FVector(0.f, 0.f, -100.f), FVector(Size.X, Size.Y, 200.f));
	AddBox(Name + TEXT("_BackWall"), Center + FVector(0.f, HalfDepth, Height * 0.5f),
		FVector(Size.X, WallThickness, Height));
	AddBox(Name + TEXT("_LeftWall"), Center + FVector(-HalfWidth, 0.f, Height * 0.5f),
		FVector(WallThickness, Size.Y, Height));
	AddBox(Name + TEXT("_RightWall"), Center + FVector(HalfWidth, 0.f, Height * 0.5f),
		FVector(WallThickness, Size.Y, Height));
	AddBox(Name + TEXT("_FrontLeft"), FVector(Center.X - DoorWidth * 0.5f - SegmentWidth * 0.5f, FrontY, Center.Z + Height * 0.5f),
		FVector(SegmentWidth, WallThickness, Height));
	AddBox(Name + TEXT("_FrontRight"), FVector(Center.X + DoorWidth * 0.5f + SegmentWidth * 0.5f, FrontY, Center.Z + Height * 0.5f),
		FVector(SegmentWidth, WallThickness, Height));
	const float LintelHeight = Height - DoorHeight;
	AddBox(Name + TEXT("_Lintel"), FVector(Center.X, FrontY, Center.Z + DoorHeight + LintelHeight * 0.5f),
		FVector(DoorWidth, WallThickness, LintelHeight));
}

void ABlackEntryStation::AddRoomLight(const FString& Name, const FVector& Location)
{
	UPointLightComponent* Light = NewObject<UPointLightComponent>(this, FName(*Name), RF_Transient);
	if (!Light || !RootComponent)
	{
		return;
	}
	Light->RegisterComponent();
	Light->AttachToComponent(RootComponent, FAttachmentTransformRules::KeepRelativeTransform);
	Light->SetRelativeLocation(Location);
	Light->SetMobility(EComponentMobility::Movable);
	Light->SetIntensity(800.f);
	Light->SetAttenuationRadius(6000.f);
	Light->SetLightColor(FLinearColor(0.65f, 0.75f, 1.0f));
}

ABlackEntryInteractiveActor* ABlackEntryStation::AddInteractiveProp(const FString& Name, const FVector& Location,
	const FVector& Size, const FText& Prompt, FName InteractionId)
{
	FActorSpawnParameters Params;
	Params.Name = FName(*Name);
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ABlackEntryInteractiveActor* Actor = GetWorld()->SpawnActor<ABlackEntryInteractiveActor>(Location, FRotator::ZeroRotator, Params);
	if (Actor)
	{
		Actor->Prompt = Prompt;
		Actor->InteractionId = InteractionId;
		if (Actor->GetMesh())
		{
			Actor->GetMesh()->SetRelativeScale3D(Size / 100.f);
		}
	}
	return Actor;
}
