// Copyright BLACK ENTRY Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "BLACK_ENTRYCharacter.h"
#include "Engine/EngineTypes.h"
#include "Player/BlackEntryLocomotionTypes.h"
#include "BlackEntryPlayerCharacter.generated.h"

class UBlackEntryFlashlightComponent;
class UBlackEntryTacticalWeaponComponent;
class UAnimSequence;
class UInputAction;
class UPointLightComponent;
class USceneComponent;
struct FInputActionValue;

UENUM(BlueprintType)
enum class EBlackEntryEquipmentState : uint8
{
	TacticalArmed UMETA(DisplayName = "Tactical Armed (M4 + Rail Light)"),
	Incapacitated UMETA(DisplayName = "Incapacitated"),
	SurvivalUnarmed UMETA(DisplayName = "Survival Unarmed (Flashlight Only)")
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnBlackEntryStaminaChanged, float, StaminaPercent);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnBlackEntryInteractionTargetChanged, bool, bHasTarget, const FText&, PromptText);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnBlackEntryFootstep, bool, bLeftFoot, float, Strength, EPhysicalSurface, SurfaceType);

/**
 * Primary first-person protagonist for BLACK ENTRY.
 * Unifies BODYCAM perspective, tactical M4 rifle stance (opening SWAT deployment),
 * transition to flashlight-only survival horror, crouching, sneaking, sprinting, and interaction.
 */
UCLASS()
class BLACK_ENTRY_API ABlackEntryPlayerCharacter : public ABLACK_ENTRYCharacter
{
	GENERATED_BODY()

public:
	ABlackEntryPlayerCharacter();

	UFUNCTION(BlueprintPure, Category = "BLACK ENTRY|Player")
	UBlackEntryFlashlightComponent* GetFlashlightComponent() const { return FlashlightComponent; }

	UFUNCTION(BlueprintPure, Category = "BLACK ENTRY|Weapon")
	UBlackEntryTacticalWeaponComponent* GetTacticalWeaponComponent() const { return TacticalWeaponComponent; }

	UFUNCTION(BlueprintPure, Category = "BLACK ENTRY|Player")
	bool IsSprinting() const { return bIsSprinting; }

	UFUNCTION(BlueprintPure, Category = "BLACK ENTRY|Player")
	bool IsSneaking() const { return bSneakHeld; }

	UFUNCTION(BlueprintPure, Category = "BLACK ENTRY|Player")
	float GetStaminaPercent() const { return MaxStamina > 0.0f ? (CurrentStamina / MaxStamina) : 0.0f; }

	UFUNCTION(BlueprintPure, Category = "BLACK ENTRY|Player")
	EBlackEntryEquipmentState GetEquipmentState() const { return EquipmentState; }

	UFUNCTION(BlueprintCallable, Category = "BLACK ENTRY|Player")
	void SetEquipmentState(EBlackEntryEquipmentState NewState);

	UFUNCTION(BlueprintPure, Category = "BLACK ENTRY|Interaction")
	bool HasInteractableTarget() const { return CurrentInteractable.GetObject() != nullptr; }

	UFUNCTION(BlueprintPure, Category = "BLACK ENTRY|Interaction")
	FText GetCurrentInteractionPrompt() const { return CurrentInteractionPrompt; }

	/** Runtime input action overrides (auto-populated by BlackEntryPlayerController if unset). */
	void SetRuntimeInputActions(
		UInputAction* InMove,
		UInputAction* InLook,
		UInputAction* InJump,
		UInputAction* InSprint,
		UInputAction* InCrouch,
		UInputAction* InSneak,
		UInputAction* InFlashlight,
		UInputAction* InInteract,
		UInputAction* InFire,
		UInputAction* InAim,
		UInputAction* InReload,
		UInputAction* InToggleCameraAngle,
		UInputAction* InEquipArmed,
		UInputAction* InEquipUnarmed);

	UFUNCTION(BlueprintCallable, Category = "BLACK ENTRY|Input")
	void StartSprint();

	UFUNCTION(BlueprintCallable, Category = "BLACK ENTRY|Input")
	void StopSprint();

	UFUNCTION(BlueprintCallable, Category = "BLACK ENTRY|Input")
	void ToggleCrouchState();

	UFUNCTION(BlueprintCallable, Category = "BLACK ENTRY|Input")
	void StartSneak();

	UFUNCTION(BlueprintCallable, Category = "BLACK ENTRY|Input")
	void StopSneak();

	UFUNCTION(BlueprintCallable, Category = "BLACK ENTRY|Input")
	void ToggleFlashlight();

	UFUNCTION(BlueprintCallable, Category = "BLACK ENTRY|Input")
	void TryInteract();

	UFUNCTION(BlueprintCallable, Category = "BLACK ENTRY|Weapon")
	void FireWeapon();

	UFUNCTION(BlueprintCallable, Category = "BLACK ENTRY|Weapon")
	void StartAim();

	UFUNCTION(BlueprintCallable, Category = "BLACK ENTRY|Weapon")
	void StopAim();

	UFUNCTION(BlueprintCallable, Category = "BLACK ENTRY|Weapon")
	void ReloadWeapon();

	UFUNCTION(BlueprintCallable, Category = "BLACK ENTRY|Camera")
	void ToggleBodycamAngle();

	UFUNCTION(BlueprintCallable, Category = "BLACK ENTRY|Player")
	void SwitchToArmedState();

	UFUNCTION(BlueprintCallable, Category = "BLACK ENTRY|Player")
	void SwitchToUnarmedState();

	UPROPERTY(BlueprintAssignable, Category = "BLACK ENTRY|Player")
	FOnBlackEntryStaminaChanged OnStaminaChanged;

	UPROPERTY(BlueprintAssignable, Category = "BLACK ENTRY|Interaction")
	FOnBlackEntryInteractionTargetChanged OnInteractionTargetChanged;

	/**
	 * Fired on the exact frame a foot lands. Camera impact, weapon kick and (when supplied) footstep
	 * audio all read this one event, so they can never drift out of sync.
	 */
	UPROPERTY(BlueprintAssignable, Category = "BLACK ENTRY|Locomotion")
	FOnBlackEntryFootstep OnFootstep;

	/** Single authoritative gait sample for this frame (camera, weapon, animation all read this). */
	UFUNCTION(BlueprintPure, Category = "BLACK ENTRY|Locomotion")
	FBlackEntryStrideState GetStrideState() const { return StrideState; }

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void Landed(const FHitResult& Hit) override;
	virtual void DoAim(float Yaw, float Pitch) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> FirstPersonArmPivot;

	/**
	 * Dedicated viewmodel light. Shines on lighting channel 1 only, which the first-person arms and the
	 * rifle additionally accept, so the held weapon stays readable in dark areas without altering the
	 * level's lighting or the world's objects.
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPointLightComponent> ViewModelLight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UBlackEntryFlashlightComponent> FlashlightComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UBlackEntryTacticalWeaponComponent> TacticalWeaponComponent;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> SprintAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> CrouchAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> SneakAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> FlashlightAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> InteractAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> FireAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> AimAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> ReloadAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> ToggleCameraAngleAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> EquipArmedAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> EquipUnarmedAction;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement|Speeds", meta = (ClampMin = 50.0f, ClampMax = 1200.0f, Units = "cm/s"))
	float WalkSpeed = 240.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement|Speeds", meta = (ClampMin = 50.0f, ClampMax = 1200.0f, Units = "cm/s"))
	float SprintSpeed = 480.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement|Speeds", meta = (ClampMin = 50.0f, ClampMax = 1200.0f, Units = "cm/s"))
	float CrouchSpeed = 160.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement|Speeds", meta = (ClampMin = 50.0f, ClampMax = 1200.0f, Units = "cm/s"))
	float SneakSpeed = 135.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement|Speeds", meta = (ClampMin = 50.0f, ClampMax = 1200.0f, Units = "cm/s"))
	float ExhaustedWalkSpeed = 155.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement|Stamina", meta = (ClampMin = 1.0f, ClampMax = 30.0f, Units = "s"))
	float MaxStamina = 6.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement|Stamina", meta = (ClampMin = 0.1f, ClampMax = 5.0f))
	float StaminaRecoveryRate = 1.15f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement|Stamina", meta = (ClampMin = 0.0f, ClampMax = 5.0f, Units = "s"))
	float StaminaRecoveryDelay = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction", meta = (ClampMin = 50.0f, ClampMax = 500.0f, Units = "cm"))
	float InteractionDistance = 230.0f;

	/** Starts in TacticalArmed (SWAT M4 deployment) and transitions to SurvivalUnarmed after the incident. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player|State")
	EBlackEntryEquipmentState EquipmentState = EBlackEntryEquipmentState::TacticalArmed;

private:
	void UpdateMovementSpeed();
	void UpdateStamina(float DeltaTime);
	void UpdateFlashlightPlacement(float DeltaTime);
	void UpdateInteractionTrace();
	void UpdateLocomotionState(float DeltaTime);
	void EmitFootstep(float Strength);
	EPhysicalSurface TraceGroundSurface() const;
	void BindExtraInputActions(UEnhancedInputComponent* EnhancedInput);

	UPROPERTY()
	TObjectPtr<UAnimSequence> RifleIdleAnim;

	UPROPERTY()
	TObjectPtr<UAnimSequence> RifleWalkAnim;

	UPROPERTY()
	TObjectPtr<UAnimSequence> RifleADSAnim;

	UPROPERTY()
	TObjectPtr<UAnimSequence> RifleFireAnim;

	UPROPERTY()
	TObjectPtr<UAnimSequence> RifleReloadAnim;

	bool bSprintHeld = false;
	bool bIsSprinting = false;
	bool bSneakHeld = false;
	bool bExhausted = false;
	bool bBoundExtraActions = false;
	bool bBoundFallbackBaseActions = false;
	bool bUsingCapsuleCameraFallback = false;
	bool bPlayingWalkAnim = false;
	bool bPlayingADSAnim = false;

	float CurrentStamina = 6.5f;
	float TimeSinceSprintStopped = 0.0f;
	float CurrentCameraEyeZ = 64.0f;
	float DeadzoneYaw = 0.0f;
	float DeadzonePitch = 0.0f;
	float ActionAnimHoldRemaining = 0.0f;

	/** Authoritative gait sample consumed by the weapon component and the bodycam modifier. */
	FBlackEntryStrideState StrideState;

	/** Monotonic gait phase accumulator; steps are derived from it, never from a second timer. */
	float PhaseAccumulator = 0.0f;
	int32 LastStepIndex = 0;
	float StepImpulseDecay = 0.0f;

	float PrevControlYaw = 0.0f;
	float PrevControlPitch = 0.0f;
	float SmoothedYawSpeed = 0.0f;
	float SmoothedPitchSpeed = 0.0f;
	float PrevForwardSpeed = 0.0f;
	float SmoothedForwardAccel = 0.0f;
	bool bAngularVelocityInitialized = false;

	UPROPERTY()
	TScriptInterface<class IBlackEntryInteractable> CurrentInteractable;

	FText CurrentInteractionPrompt;
};
