#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "Core/MarsInteractable.h"
#include "Items/MarsItemTypes.h"
#include "MarsTrackedRover.generated.h"

class UBoxComponent;
class UCameraComponent;
class USpringArmComponent;
class USpotLightComponent;
class UPointLightComponent;
class UStaticMeshComponent;
class AMarsCharacter;
class ARoverTaskSite;

/** RV-1 subsystems that wear and get serviced at the vehicle bay. */
UENUM()
enum class EMarsRoverSystem : uint8
{
	TreadL,
	TreadR,
	Suspension,
	Drill,
	Battery,
	Hull
};

/**
 * RV-1 "MULE" tracked armoured rover (replaces the flyable shuttle). Walk up in a sealed suit and press E
 * to climb into the pressurised cab; E again to climb out.
 *
 * Drive model (kinematic, Mars 0.38 g):
 *  - Differential skid-steer: W/S drive both tracks, A/D counter-rotate them (pivot turns on the spot).
 *  - Each track has its own speed; the hull follows the terrain on four contact points (pitch / roll) and
 *    five sprung road wheels per side bob over rocks and dunes. Steep slopes (> 30 deg) bleed traction.
 *  - Continuous track loops: every tread link travels around sprocket and idler in proportion to that
 *    track's speed; road wheels, sprockets and idlers spin to match.
 *  - Mouse: 360-degree free-look orbit camera; V toggles the interior cockpit view (dash, inclinometer,
 *    radar, battery, sample store). L: headlights. SHIFT: high gear. R (hold, stopped at a marked site):
 *    deploy the drill arm / seismic package / salvage claw.
 * Systems: 24 kWh battery (drains with motor load, recharges at the vehicle bay), cabin O2 reserve that
 * tops up the driver's suit, chilled sample store that is unloaded when you dock at the bay.
 */
UCLASS(Blueprintable)
class MARSSURVIVAL_API AMarsTrackedRover : public APawn, public IMarsInteractable
{
	GENERATED_BODY()

public:
	AMarsTrackedRover();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

	// IMarsInteractable
	virtual void Interact_Implementation(AMarsCharacter* InteractingCharacter) override;
	virtual FText GetInteractionPrompt_Implementation(AMarsCharacter* InteractingCharacter) const override;

	void Board(AMarsCharacter* Character);
	bool TryExit();
	/** Save / load: place the rover (keeps the internal heading in sync). */
	void PlaceRover(const FTransform& Xf);

	AMarsCharacter* GetDriver() const { return Driver.Get(); }
	float GetSpeedKmh() const { return FMath::Abs(Speed) * 0.036f; }
	float GetSpeedSigned01() const { return Speed / MaxSpeedCmS; }
	float GetBattery01() const { return BatteryWh / BatteryCapacityWh; }
	float GetO2Reserve01() const { return O2ReserveLiters / O2ReserveCapacity; }
	float GetPitchDeg() const { return BodyPitch; }
	float GetRollDeg() const { return BodyRoll; }
	float GetLeftTrack01() const { return TrackL; }
	float GetRightTrack01() const { return TrackR; }
	float GetMotorLoad01() const { return MotorLoad; }
	bool IsDocked() const { return bDocked; }
	bool IsCockpitView() const { return bCockpitView; }
	bool AreLightsOn() const { return bLights; }
	bool IsHighGear() const { return bHighGear; }
	float GetToolProgress01() const { return ToolProgress; }
	FString GetToolStatus() const { return ToolStatus; }
	const TArray<FMarsInventorySlot>& GetCargo() const { return Cargo; }
	int32 GetCargoCount() const;
	void AddCargo(EMarsItemType Type, int32 Count);
	/** Nearest task site within reach of the tool arm (null if none). */
	ARoverTaskSite* FindToolSite(float RadiusCm = 2600.0f) const;

	/** Distance (2D, cm) from the bay. */
	float DistanceToBay() const { return FVector::Dist2D(GetActorLocation(), DockLocation); }

	// ---- Maintenance: everything wears with use; the vehicle bay service terminal puts it right ----
	static constexpr int32 NumSystems = 6;
	float GetWear(EMarsRoverSystem System) const;
	void SetWear(EMarsRoverSystem System, float Wear01);
	/** Takes Amount of wear off one subsystem (service). Returns the wear left. */
	float Service(EMarsRoverSystem System, float Amount);
	static FString SystemName(EMarsRoverSystem System);
	/** 0..1: how fit RV-1 is for a long expedition (the worst subsystems weigh most). */
	float GetReadiness01() const;
	float GetMotorTempC() const { return MotorTempC; }
	/** Motor controllers derating for heat (on above 95 C, off again below 80 C). */
	bool IsOverheating() const { return bThermalDerate; }
	/** Fraction of outside radiation that reaches the cab (armour; worse with hull damage). */
	float GetRadiationTransmission() const { return FMath::Lerp(0.45f, 0.85f, HullDamage); }
	/** Battery capacity left after cycling wear. */
	float GetEffectiveCapacityWh() const { return BatteryCapacityWh * (1.0f - 0.3f * BatteryWear); }
	TArray<float> GetWearArray() const;
	void SetWearArray(const TArray<float>& In);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rover|Maintenance", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float TreadWearL = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rover|Maintenance", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float TreadWearR = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rover|Maintenance", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SuspensionWear = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rover|Maintenance", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float DrillWear = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rover|Maintenance", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BatteryWear = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rover|Maintenance", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HullDamage = 0.0f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UBoxComponent> Hull;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> Visual;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USpringArmComponent> Boom;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UCameraComponent> ChaseCamera;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UCameraComponent> CabCamera;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USpotLightComponent> HeadlightL;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USpotLightComponent> HeadlightR;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPointLightComponent> CabLight;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rover")
	float BatteryCapacityWh = 24000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rover")
	float BatteryWh = 24000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rover")
	float O2ReserveCapacity = 5000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rover")
	float O2ReserveLiters = 5000.0f;

	/** Vehicle bay (charging pad beside the airlock). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rover")
	FVector DockLocation = FVector::ZeroVector;

	/** Top speed in low / high gear (cm/s). 1100 = ~40 km/h. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rover")
	float MaxSpeedCmS = 850.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rover")
	float HighGearSpeedCmS = 1250.0f;

	/** Pivot-turn rate (deg/s) with the tracks fully counter-rotating. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rover")
	float MaxYawRate = 46.0f;

	UPROPERTY(Transient)
	TArray<FMarsInventorySlot> Cargo;

private:
	// Input
	void MoveForwardInput(float V) { InForward = V; }
	void MoveRightInput(float V) { InTurn = V; }
	void TurnInput(float V) { InYaw = V; }
	void LookUpInput(float V) { InLook = V; }
	void GearPressed() { bHighGear = !bHighGear; }
	void ToolPressed() { bToolHeld = true; }
	void ToolReleased() { bToolHeld = false; }
	void ExitPressed() { TryExit(); }
	void ToggleLights();
	void ToggleCamera();
	void PausePressed();
	void ToggleHUDPressed();
	void ToggleMapPressed();
	void TalkPressed();

	// Simulation
	void BuildRover();
	void BuildTrack(int32 Side);
	void BuildDrillRig();
	void BuildCockpit();
	void BuildDriverFigure();
	void UpdateDrive(float DeltaTime);
	void UpdateTracks(float DeltaTime);
	void UpdateSystems(float DeltaTime);
	void UpdateTool(float DeltaTime);
	void UpdateCockpit(float DeltaTime);
	void UpdateCamera(float DeltaTime);
	void UpdateAudio(float DeltaTime);
	/** Wear, heat and their consequences; A.R.I.A. calls out a subsystem crossing 50 % / 80 %. */
	void UpdateWear(float DeltaTime);
	void AddDamage(EMarsRoverSystem System, float Amount, const TCHAR* Why);
	float GroundZ(const FVector& At, bool& bHit) const;
	/** Light cargo (salvage, parts) into the inventory; heavy samples stay for the two-handed carry. */
	void UnloadLightCargoTo(AMarsCharacter* Character);

	/**
	 * Belt centre-line of one track this frame (visual space X/Z): over the top rollers, around the idler,
	 * under every road wheel at its current suspension height, around the sprocket. Links are spread
	 * evenly along it, so the belt always wraps the wheels it rides on.
	 */
	void BuildTrackPath(int32 SideIndex, TArray<FVector2D>& OutPoints, TArray<float>& OutCumulative, float& OutLength) const;

	// Rear cargo hatch (walk to the back of the rover and press E)
	bool IsAtRearHatch(const AMarsCharacter* Character) const;
	void UseRearHatch(AMarsCharacter* Character);
	FText RearHatchPrompt(const AMarsCharacter* Character) const;

	TWeakObjectPtr<AMarsCharacter> Driver;
	TWeakObjectPtr<AActor> TerrainActor;

	// Animated parts
	UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> LinksL;
	UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> LinksR;
	UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> WheelsL;   // road wheels (spin) inside bogie pivots
	UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> WheelsR;
	UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> BogiesL;   // vertical suspension travel
	UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> BogiesR;
	UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> Sprockets; // drive sprockets + idlers (spin)
	UPROPERTY(Transient) TObjectPtr<USceneComponent> RadarDish;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> TailLights;

	// Drill rig: slewing base -> boom (hydraulic ram) -> vertical mast with twin rails -> carriage -> spinning string.
	UPROPERTY(Transient) TObjectPtr<USceneComponent> DrillBase;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> DrillBoom;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> DrillMast;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> DrillCarriage;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> DrillSpin;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> RamPivot;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> RamRod;

	// Cockpit controls that move.
	UPROPERTY(Transient) TObjectPtr<USceneComponent> Yoke;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> GearLever;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> LightToggle;
	UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> GaugeNeedles;  // speed, battery, cabin O2, motor load
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> CockpitLamps;

	// Seated driver (the player's suit, visible from outside; in the cab view you see your own arms and legs).
	UPROPERTY(Transient) TObjectPtr<USceneComponent> DriverFigure;
	UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> DriverUpperBody;   // hidden in the cab view (your own head)
	UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> ArmBones;          // upper L, fore L, upper R, fore R
	UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> DriverAll;

	// Rear cargo hatch + visible sample canisters inside.
	UPROPERTY(Transient) TObjectPtr<USceneComponent> RearHatch;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> CargoCanisters;

	// Drive state
	float InForward = 0.0f, InTurn = 0.0f, InYaw = 0.0f, InLook = 0.0f;
	bool bHighGear = false;
	bool bToolHeld = false;
	bool bLights = true;
	bool bCockpitView = false;
	bool bDocked = true;
	float TrackL = 0.0f, TrackR = 0.0f;        // -1..1 commanded-then-smoothed track speeds
	float TrackDistL = 0.0f, TrackDistR = 0.0f; // cm travelled by each belt (link animation)
	float Speed = 0.0f;                        // cm/s along the heading
	float Yaw = 0.0f;
	float BodyPitch = 0.0f, BodyRoll = 0.0f;
	float MotorLoad = 0.0f;
	float WheelOffsetL[5] = { 0 }, WheelOffsetR[5] = { 0 };
	float CameraYawOffset = 0.0f;
	float CameraPitch = -14.0f;
	float CabYaw = 0.0f, CabPitch = 0.0f;
	float LookIdle = 0.0f;
	float WarnCooldown = 0.0f;
	float BumpCooldown = 0.0f;
	float ToolProgress = 0.0f;
	float ToolExtend = 0.0f;
	float AutoDriveTime = 0.0f;
	float LastGroundZ = 0.0f;
	float VelZ = 0.0f;
	float GrindTimer = 0.0f;
	float BitSpin = 0.0f;
	float DrillDepth = 0.0f;
	float DustTimer = 0.0f;
	float YokeRoll = 0.0f, YokePitch = 0.0f;
	float GearAngle = 0.0f;
	float HatchOpen = 0.0f, HatchHold = 0.0f;
	float RelayTimer = 3.0f;
	bool bFigureShownInCab = true;
	// Maintenance / feel
	float MotorTempC = -20.0f;
	float PitchVel = 0.0f, RollVel = 0.0f;
	float WearAnnounced[6] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
	float RoverAriaCooldown = 0.0f;
	float ToggleKick = 0.0f, GearKick = 0.0f;
	float ToggleAngle = -28.0f, ToggleVel = 0.0f, GearVel = 0.0f;
	bool bPrevLights = true, bPrevHighGear = false;
	float LeakWarnCooldown = 0.0f;
	bool bThermalDerate = false;
	FString ToolStatus;
	TWeakObjectPtr<ARoverTaskSite> ToolSite;
};
