#include "Player/MarsCharacter.h"

#include "MarsSurvival.h"
#include "AI/AriaSubsystem.h"
#include "Audio/MarsAudioManager.h"
#include "Audio/MarsProceduralSynth.h"
#include "Audio/AriaVoiceComponent.h"
#include "Core/MarsTutorialManager.h"
#include "Base/MarsBaseModule.h"
#include "Core/MarsGameMode.h"
#include "Core/MarsInteractable.h"
#include "Core/MarsHUD.h"
#include "Core/MarsUserSettings.h"
#include "Props/MarsPropBuilder.h"
#include "Player/MarsSuitViewmodel.h"
#include "Vehicles/MarsTrackedRover.h"
#include "EngineUtils.h"
#include "Player/PlayerFatigueComponent.h"
#include "Components/SpotLightComponent.h"
#include "Items/MarsPickup.h"
#include "World/MarsSolarStormManager.h"
#include "Core/MarsNarrativeDirector.h"
#include "Equipment/FuturisticGlock18.h"
#include "Equipment/MarsTools.h"
#include "Hallucination/HallucinationDirectorComponent.h"
#include "Player/MarsClaustrophobiaComponent.h"
#include "Core/MarsDirector.h"
#include "Hallucination/HallucinationPhantom.h"
#include "Items/MarsInventoryComponent.h"
#include "Items/MarsItemLibrary.h"
#include "Player/EVASuitComponent.h"
#include "Rendering/RetroPostProcessComponent.h"
#include "World/MarsEnvironmentSubsystem.h"
#include "World/MarsStationSubsystem.h"
#include "World/SurfaceBeacon.h"
#include "World/MarsWreck.h"
#include "World/MarsRoofAccess.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/InputSettings.h"
#include "Stations/MarsCctvBank.h"
#include "UI/MarsAriaTerminalWidget.h"
#include "UI/MarsCctvWidget.h"
#include "UI/MarsEpilogueWidget.h"
#include "UI/MarsMinigameWidget.h"
#include "World/MarsCargoCrate.h"
#include "World/MarsVentHatch.h"
#include "World/MarsLadder.h"
#include "World/MarsBulkheadDoor.h"
#include "Engine/OverlapResult.h"
#include "Core/MarsHints.h"
#include "Audio/MarsSpeechEngine.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
	// Mars surface atmosphere: ~95% CO2, 0.13% O2, ~0.6 kPa.
	constexpr float MarsAmbientPressureKpa = 0.6f;
	constexpr float MarsAmbientCo2Ppm = 950000.0f;
	constexpr float MarsAmbientO2Fraction = 0.0013f;

	FMarsBeltSlot Belt(EMarsItemType Type, const TCHAR* Name, bool bCount)
	{
		FMarsBeltSlot S;
		S.ItemType = Type;
		S.ShortName = Name;
		S.bShowCount = bCount;
		return S;
	}
}

AMarsCharacter::AMarsCharacter()
{
	PrimaryActorTick.bCanEverTick = true;

	GetCapsuleComponent()->InitCapsuleSize(38.0f, 90.0f);

	FirstPersonCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FirstPersonCamera"));
	FirstPersonCamera->SetupAttachment(GetCapsuleComponent());
	FirstPersonCamera->SetRelativeLocation(FVector(0.0f, 0.0f, 68.0f));
	FirstPersonCamera->bUsePawnControlRotation = true;
	FirstPersonCamera->SetFieldOfView(80.0f);

	SuitViewmodel = CreateDefaultSubobject<UMarsSuitViewmodel>(TEXT("SuitViewmodel"));
	SuitViewmodel->SetupAttachment(FirstPersonCamera);

	Fatigue = CreateDefaultSubobject<UPlayerFatigueComponent>(TEXT("Fatigue"));

	HelmetLamp = CreateDefaultSubobject<USpotLightComponent>(TEXT("HelmetLamp"));
	HelmetLamp->SetupAttachment(FirstPersonCamera);
	HelmetLamp->SetRelativeLocation(FVector(10.0f, 12.0f, 8.0f));
	HelmetLamp->SetIntensityUnits(ELightUnits::Lumens);
	HelmetLamp->SetIntensity(1800.0f);
	HelmetLamp->SetAttenuationRadius(2600.0f);
	HelmetLamp->SetInnerConeAngle(14.0f);
	HelmetLamp->SetOuterConeAngle(30.0f);
	HelmetLamp->SetLightColor(FLinearColor(0.85f, 0.92f, 1.0f));
	HelmetLamp->SetCastShadows(false);
	HelmetLamp->SetVolumetricScatteringIntensity(4.0f);
	HelmetLamp->SetVisibility(false);

	Biometrics = CreateDefaultSubobject<UPlayerBiometricsComponent>(TEXT("Biometrics"));
	Suit = CreateDefaultSubobject<UEVASuitComponent>(TEXT("EVASuit"));
	Inventory = CreateDefaultSubobject<UMarsInventoryComponent>(TEXT("Inventory"));
	HallucinationDirector = CreateDefaultSubobject<UHallucinationDirectorComponent>(TEXT("HallucinationDirector"));
	Claustrophobia = CreateDefaultSubobject<UMarsClaustrophobiaComponent>(TEXT("Claustrophobia"));
	RetroPostProcess = CreateDefaultSubobject<URetroPostProcessComponent>(TEXT("RetroPostProcess"));
	AudioManager = CreateDefaultSubobject<UMarsAudioManager>(TEXT("AudioManager"));
	Synth = CreateDefaultSubobject<UMarsProceduralSynth>(TEXT("ProceduralSynth"));
	Synth->SetupAttachment(GetCapsuleComponent());
	AriaVoice = CreateDefaultSubobject<UAriaVoiceComponent>(TEXT("AriaVoice"));

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->GravityScale = 0.38f; // 3.72 m/s^2
	Move->JumpZVelocity = 280.0f;
	Move->AirControl = 0.25f;
	Move->MaxWalkSpeed = BaseWalkSpeed;
	Move->BrakingDecelerationWalking = 1200.0f;
	Move->NavAgentProps.bCanCrouch = true;
	Move->SetCrouchedHalfHeight(50.0f);
	Move->MaxWalkSpeedCrouched = 140.0f;

	EquipmentClasses.Add(EMarsItemType::Glock18, AFuturisticGlock18::StaticClass());
	EquipmentClasses.Add(EMarsItemType::WeldSealantGun, AWeldSealantTool::StaticClass());
	EquipmentClasses.Add(EMarsItemType::TorqueWrench, ATorqueWrenchTool::StaticClass());
	EquipmentClasses.Add(EMarsItemType::RadiationDosimeter, ARadiationDosimeter::StaticClass());

	BeltSlots =
	{
		Belt(EMarsItemType::Glock18, TEXT("G-18"), false),
		Belt(EMarsItemType::WeldSealantGun, TEXT("WELD"), false),
		Belt(EMarsItemType::TorqueWrench, TEXT("TORQ"), false),
		Belt(EMarsItemType::RadiationDosimeter, TEXT("DOSE"), false),
		Belt(EMarsItemType::WaterPouch, TEXT("H2O"), true),
		Belt(EMarsItemType::FoodRation, TEXT("FOOD"), true)
	};

	BeaconClass = ASurfaceBeacon::StaticClass();
}

void AMarsCharacter::BeginPlay()
{
	Super::BeginPlay();
	GrantStartingLoadout();
	Biometrics->OnDeath.AddDynamic(this, &AMarsCharacter::HandleDeath);
	Biometrics->OnDiseaseStageChanged.AddDynamic(this, &AMarsCharacter::HandleStageChanged);
	if (bStartInSuit)
	{
		Suit->DonSuit();
	}
	FMarsUserSettings::Get().Apply(GetWorld());

	// Dev capture flags: "-AutoEquip=1" equips a belt slot, "-AutoWrist" raises the wrist computer.
	int32 AutoSlot = 0;
	if (FParse::Value(FCommandLine::Get(), TEXT("AutoEquip="), AutoSlot) && AutoSlot > 0)
	{
		FTimerHandle H;
		GetWorldTimerManager().SetTimer(H, FTimerDelegate::CreateWeakLambda(this, [this, AutoSlot]() { UseBeltSlot(AutoSlot - 1); }), 3.0f, false);
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("AutoBoard")))
	{
		FTimerHandle BoardHandle;
		GetWorldTimerManager().SetTimer(BoardHandle, FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			for (TActorIterator<AMarsTrackedRover> It(GetWorld()); It; ++It)
			{
				It->Board(this);
				break;
			}
		}), 2.0f, false);
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("AutoWrist")) && SuitViewmodel)
	{
		SuitViewmodel->ToggleRaised();
	}
}

void AMarsCharacter::GrantStartingLoadout()
{
	if (Inventory->GetSlots().Num() > 0)
	{
		return;
	}
	Inventory->AddItem(EMarsItemType::Glock18, 1);
	Inventory->AddItem(EMarsItemType::Ammo9mm, 33);
	Inventory->AddItem(EMarsItemType::WeldSealantGun, 1);
	Inventory->AddItem(EMarsItemType::SealantCartridge, 1);
	Inventory->AddItem(EMarsItemType::TorqueWrench, 1);
	Inventory->AddItem(EMarsItemType::RadiationDosimeter, 1);
	Inventory->AddItem(EMarsItemType::MethyleneBlueCartridge, 1);
	Inventory->AddItem(EMarsItemType::WaterPouch, 1);
	Inventory->AddItem(EMarsItemType::FoodRation, 1);
	Inventory->AddItem(EMarsItemType::SurfaceBeacon, 3);
}

// ----------------------------------------------------------------------------
// Tick
// ----------------------------------------------------------------------------

void AMarsCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UpdateLadder();
	if (DevWalkTime > 0.0f)
	{
		DevWalkTime -= DeltaTime;
		MoveForward(1.0f);
		if (DevWalkTime <= 0.0f)
		{
			UE_LOG(LogMarsSurvival, Log, TEXT("MarsWalk done at %s in %s"), *GetActorLocation().ToCompactString(), CurrentModule.IsValid() ? *CurrentModule->GetModuleName() : TEXT("(outside)"));
		}
	}
	UpdateDevRoute(DeltaTime);
	UpdateNotifications(DeltaTime);
	if (bIsDead)
	{
		return;
	}

	UpdateCurrentModule();
	UpdateBreathingEnvironment(DeltaTime);
	UpdateInteractionFocus();
	UpdateMovement(DeltaTime);
	UpdateTremor(DeltaTime);
	UpdateViewFeel(DeltaTime);
	UpdateSleep(DeltaTime);
	UpdateCarryModel(DeltaTime);

	if (bInteractHeld && FocusedActor.IsValid())
	{
		IMarsInteractable::Execute_InteractHold(FocusedActor.Get(), this, DeltaTime);
	}
}

void AMarsCharacter::UpdateCurrentModule()
{
	const UMarsStationSubsystem* Station = GetWorld()->GetSubsystem<UMarsStationSubsystem>();
	const FVector Eye = FirstPersonCamera->GetComponentLocation();
	AMarsBaseModule* Found = Station ? Station->FindModuleContainingPoint(Eye) : nullptr;
	// Doorways sit inside the wall thickness between two interior volumes. Don't treat that gap as the
	// Martian surface (it used to hit the lungs with 0.6 kPa for a frame -> hypoxia, panic, HR spike).
	if (!Found && CurrentModule.IsValid() && CurrentModule->IsPointInside(Eye, 160.0f))
	{
		Found = CurrentModule.Get();
	}
	if (!Found && Station)
	{
		for (AMarsBaseModule* M : Station->GetModules())
		{
			if (M && M->IsPointInside(Eye, 60.0f))
			{
				Found = M;
				break;
			}
		}
	}
	CurrentModule = Found;

	// The upper deck: A.R.I.A. points you at the stairs the first time you are in the stairwell, and walks you
	// through Floor 2 the first time you arrive there (which also ticks the UPPER DECK tutorial card).
	if (Found && Found != LastHintModule.Get())
	{
		LastHintModule = Found;
		const EMarsModuleType Type = Found->ModuleType;
		const bool bUpperRoom = Type == EMarsModuleType::ObservationDeck || Type == EMarsModuleType::CrewLounge
			|| Type == EMarsModuleType::AriaCore || Type == EMarsModuleType::UpperBioDome || Found->bFloorOpening;
		if (bUpperRoom)
		{
			MarsHints::Trigger(this, TEXT("UpperDeck"));
			AMarsTutorialManager::Report(this, TEXT("ReachedUpperDeck"));
		}
		else if (Type == EMarsModuleType::Stairwell)
		{
			MarsHints::Trigger(this, TEXT("Floor2Stairs"));
		}
	}
}

void AMarsCharacter::UpdateBreathingEnvironment(float DeltaTime)
{
	const UMarsEnvironmentSubsystem* Env = GetWorld()->GetSubsystem<UMarsEnvironmentSubsystem>();
	const float ExternalTemp = Env ? Env->GetAmbientTemperatureC() : -60.0f;
	const float Storm = Env ? Env->GetStormIntensity() : 0.0f;

	AMarsBaseModule* Module = CurrentModule.Get();
	const bool bOutside = Module == nullptr;
	const float LocalTemp = bOutside ? ExternalTemp : Module->CurrentTemperatureC;

	Suit->UpdateSuit(DeltaTime, Biometrics->HeartRateBpm, LocalTemp, Storm, bOutside);

	if (Suit->IsHelmetSealed())
	{
		float Pressure, Co2, O2;
		Suit->GetBreathingEnvironment(Pressure, Co2, O2);
		const bool bHeated = Suit->BatteryWh > 0.0f;
		Biometrics->SetEnvironmentalConditions(Pressure, Co2, bHeated ? 22.0f : LocalTemp, O2, 0.0f);

		// Heater dead outside: hypothermia in ~2.5 real minutes (faster at night).
		if (!bHeated && bOutside)
		{
			ColdExposureSeconds += DeltaTime * (ExternalTemp < -60.0f ? 1.6f : 1.0f);
			Biometrics->Stamina = FMath::Max(Biometrics->Stamina - DeltaTime * 0.02f, 0.0f);
			if (FMath::Fmod(ColdExposureSeconds, 20.0f) < DeltaTime)
			{
				ShowNotification(FText::FromString(TEXT("SUIT HEATER OFFLINE - HYPOTHERMIA. RETURN TO BASE OR THE ROVER CAB")), 4.0f);
			}
			if (ColdExposureSeconds > 150.0f)
			{
				Biometrics->KillFromExposure(TEXT("Hypothermia (suit battery depleted)"));
			}
		}
		else
		{
			ColdExposureSeconds = FMath::Max(ColdExposureSeconds - DeltaTime * 2.0f, 0.0f);
		}
	}
	else if (Module)
	{
		Biometrics->SetEnvironmentalConditions(Module->CurrentPressureKpa, Module->CurrentCo2Ppm, Module->CurrentTemperatureC,
			Module->CurrentO2Fraction, Module->DustContamination);
	}
	else
	{
		Biometrics->SetEnvironmentalConditions(MarsAmbientPressureKpa, MarsAmbientCo2Ppm, ExternalTemp, MarsAmbientO2Fraction, 0.6f + 0.4f * Storm);
	}

	Biometrics->SetOnEVA(bOutside);
	if (bOutside && !bWasOutside && Env && Env->IsNight())
	{
		ShowNotification(FText::FromString(FString::Printf(TEXT("MARTIAN NIGHT %.0f C - SUIT HEATERS AT MAXIMUM, BATTERY DRAIN x2"), ExternalTemp)), 4.0f);
	}
	bWasOutside = bOutside;
	Biometrics->SetDustStormActive(bOutside && Storm > 0.5f);

	const UMarsSolarStormManager* SolarStorm = UMarsSolarStormManager::Get(this);
	const float Shelter = SolarStorm ? SolarStorm->GetIndoorDoseFactor(Module) : (bOutside ? 1.0f : 0.25f);
	const float Spe = Env ? Env->GetSolarParticleDoseRateMsvPerHour() * Shelter : 0.0f;
	Biometrics->SetAdditionalDoseRate(Spe + HazardDoseRateMsvPerHour);

	if (Module && Suit->DustLoad > 0.01f)
	{
		const float Transfer = Suit->DustLoad * 0.15f * DeltaTime;
		Module->AddDustContamination(Transfer);
		Suit->RemoveDust(Transfer);
	}
}

void AMarsCharacter::UpdateInteractionFocus()
{
	const AActor* PrevFocus = FocusedActor.Get();
	FocusedActor.Reset();
	FocusPrompt = FText::GetEmpty();

	const FVector Start = FirstPersonCamera->GetComponentLocation();
	const FVector End = Start + FirstPersonCamera->GetForwardVector() * InteractionRangeCm;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(MarsInteractTrace), false, this);
	if (EquippedItem)
	{
		Params.AddIgnoredActor(EquippedItem);
	}
	if (CarryModel)
	{
		Params.AddIgnoredActor(CarryModel);
	}

	FHitResult Hit;
	if (GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params))
	{
		AActor* HitActor = Hit.GetActor();
		if (HitActor && HitActor->GetClass()->ImplementsInterface(UMarsInteractable::StaticClass()))
		{
			FocusedActor = HitActor;
			FocusPrompt = IMarsInteractable::Execute_GetInteractionPrompt(HitActor, this);
		}
	}
	// HUD focus brackets close in on a new target; a press flashes them.
	const float Dt = GetWorld()->GetDeltaSeconds();
	FocusAge = FocusedActor.Get() != PrevFocus ? 0.0f : FocusAge + Dt;
	InteractFlash = FMath::Max(InteractFlash - Dt * 4.0f, 0.0f);
}

void AMarsCharacter::UpdateMovement(float DeltaTime)
{
	const float Base = Suit->IsSuitDonned() ? SuitedWalkSpeed : BaseWalkSpeed;
	const float ThyroidFactor = FMath::Lerp(0.7f, 1.0f, Biometrics->ThyroidFunction);
	const float OxygenFactor = FMath::Clamp(Biometrics->EffectiveO2SaturationPct / 90.0f, 0.45f, 1.0f);
	const float StageFactor = Biometrics->GetDiseaseStage() == EDiseaseStage::SystemicCollapse ? 0.55f : 1.0f;

	const float Speed2D = GetVelocity().Size2D();
	const bool bMoving = Speed2D > 30.0f && !GetCharacterMovement()->IsFalling();
	// A core or crate in both arms: no sprinting and a slower, heavier walk.
	const bool bSprinting = Biometrics->SetSprinting(bWantsSprint && bMoving && !IsCarrying());
	const float CarryFactor = IsCarrying() ? 0.72f : 1.0f;
	GetCharacterMovement()->MaxWalkSpeed = Base * ThyroidFactor * OxygenFactor * StageFactor * CarryFactor * (bSprinting ? SprintMultiplier : 1.0f);
	// Walking around the station is light work (~+3 bpm); only sprinting really loads the heart.
	Biometrics->SetExertion(FMath::Clamp(Speed2D / FMath::Max(Base, 1.0f), 0.0f, 1.0f) * (bSprinting ? 1.0f : 0.1f));

	// Footsteps: the boots answer in the voice of whatever they are on (deck plate, regolith, the hollow duct box,
	// stair grating, a wreck's hull). Low gravity and the suit make for long strides; crouched steps are short and
	// quiet. Each footfall also drops the head a little - the weight of the suit settling on one leg.
	SinceLanded += DeltaTime;
	if (ActiveLadder.IsValid())
	{
		// Climbing: a boot or glove on a rung every 28 cm, metal on metal, and a small pull of the body each time.
		const float Vz = FMath::Abs(GetVelocity().Z);
		if (Vz > 20.0f)
		{
			LadderRung += Vz * DeltaTime;
			if (LadderRung >= 28.0f)
			{
				LadderRung -= 28.0f;
				++StepCount;
				if (AudioManager)
				{
					AudioManager->PlayFootstep(0.65f, 3);
				}
				AddViewImpulse(0.3f);
			}
		}
	}
	else
	{
		LadderRung = 0.0f;
	}
	if (bMoving)
	{
		StrideNow = bIsCrouched ? 95.0f : (bSprinting ? 170.0f : 130.0f);
		StepDistance += Speed2D * DeltaTime;
		if (StepDistance >= StrideNow)
		{
			StepDistance -= StrideNow;
			StepDistance = FMath::Min(StepDistance, StrideNow * 0.5f);
			++StepCount;
			const int32 Surface = GetFootSurface();
			float Gain = Surface == 1 ? 0.5f : 1.0f;
			Gain *= bIsCrouched ? 0.55f : (bSprinting ? 1.2f : 1.0f);
			Gain *= IsCarrying() ? 1.25f : 1.0f;
			if (AudioManager)
			{
				AudioManager->PlayFootstep(Gain, Surface);
			}
			static const bool bLogSteps = FParse::Param(FCommandLine::Get(), TEXT("LogSteps"));
			if (bLogSteps)
			{
				UE_LOG(LogMarsSurvival, Log, TEXT("Step %d: surface %d gain %.2f in %s"), StepCount, Surface, Gain,
					CurrentModule.IsValid() ? *CurrentModule->GetModuleName() : TEXT("(outside)"));
			}
			AddViewImpulse((bSprinting ? 0.9f : 0.55f) * (IsCarrying() ? 1.6f : 1.0f) * (bIsCrouched ? 0.5f : 1.0f));
		}
	}
	else if (!GetCharacterMovement()->IsFalling())
	{
		// Standing still: settle onto the next foot so walking off again starts from a planted step.
		StepDistance = FMath::FInterpTo(StepDistance, StepDistance < StrideNow * 0.5f ? 0.0f : StrideNow, DeltaTime, 3.0f);
	}
}

int32 AMarsCharacter::GetFootSurface(const FHitResult* FloorHit) const
{
	const FHitResult& Floor = FloorHit ? *FloorHit : GetCharacterMovement()->CurrentFloor.HitResult;
	if (ActiveLadder.IsValid())
	{
		return 3;
	}
	if (const AMarsBaseModule* M = CurrentModule.Get())
	{
		if (M->ModuleType == EMarsModuleType::Stairwell)
		{
			// Treads and landings are open grating; the stairwell's own floor plate is deck.
			return (Floor.bBlockingHit && Floor.ImpactPoint.Z > M->GetActorLocation().Z + 12.0f) ? 3 : 0;
		}
		const FString Name = M->GetModuleName();
		if (Name.Contains(TEXT("DUCT")) || Name.Contains(TEXT("CHUTE")))
		{
			return 2;
		}
		return 0;
	}
	const AActor* FloorActor = Floor.GetActor();
	for (const AActor* A = FloorActor; A; A = A->GetAttachParentActor())
	{
		if (A->IsA<AMarsWreck>() || A->IsA<AMarsTrackedRover>())
		{
			return 4;
		}
	}
	return 1;
}

void AMarsCharacter::AddViewImpulse(float DownCm, float NodDegrees)
{
	// Velocity kicks, so repeated nudges blend instead of snapping to a pose.
	ImpulseDownVel += DownCm * 14.0f;
	ImpulseNodVel += NodDegrees * 14.0f;
}

void AMarsCharacter::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	const float FallSpeed = -GetVelocity().Z;
	if (FallSpeed < 120.0f || SinceLanded < 0.25f)
	{
		return;
	}
	SinceLanded = 0.0f;
	// Mars gravity: a flat jump lands at ~280 cm/s, a drop off the upper deck rail at ~600. Map that to the
	// weight of the landing: the head dips, the view nods, the boots and the suit's bearings sound.
	const float Strength = FMath::Clamp((FallSpeed - 150.0f) / 520.0f, 0.0f, 1.0f);
	UE_LOG(LogMarsSurvival, Log, TEXT("Landed: %.0f cm/s, weight %.2f, surface %d"), FallSpeed, Strength, GetFootSurface(&Hit));
	AddViewImpulse(2.5f + 9.0f * Strength, 0.6f + 2.4f * Strength);
	if (AudioManager)
	{
		AudioManager->PlayLandingThud(Strength, GetFootSurface(&Hit));
	}
	if (Strength > 0.45f)
	{
		AddCameraShake(Strength * 0.8f);
	}
	// Footfall rhythm restarts from the landing foot.
	StepDistance = 0.0f;
}

void AMarsCharacter::UpdateTremor(float DeltaTime)
{
	// Stage 2+: micro-tremor / camera sway that genuinely moves the aim (weapon and wrench precision).
	const int32 Stage = Biometrics->GetStageIndex();
	const float Amp = FMath::Max(Stage - 1, 0) * 0.18f + Biometrics->PanicLevel * 0.12f + (Stage >= 4 ? 0.35f : 0.0f);
	if (Amp <= 0.0f || !Controller)
	{
		return;
	}
	TremorTime += DeltaTime * (2.0f + Stage);
	const FVector2D Now(FMath::PerlinNoise1D(TremorTime) * Amp, FMath::PerlinNoise1D(TremorTime + 37.3f) * Amp);
	const FVector2D Delta = Now - LastTremor;
	LastTremor = Now;
	AddControllerPitchInput(Delta.X);
	AddControllerYawInput(Delta.Y);
}

void AMarsCharacter::UpdateNotifications(float DeltaTime)
{
	for (int32 i = Notifications.Num() - 1; i >= 0; --i)
	{
		Notifications[i].RemainingSeconds -= DeltaTime;
		if (Notifications[i].RemainingSeconds <= 0.0f)
		{
			Notifications.RemoveAt(i);
		}
	}
	PanelRemaining = FMath::Max(PanelRemaining - DeltaTime, 0.0f);
	DiagnosticRemaining = FMath::Max(DiagnosticRemaining - DeltaTime, 0.0f);
}

// ----------------------------------------------------------------------------
// Input
// ----------------------------------------------------------------------------

void AMarsCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	PlayerInputComponent->BindAxis(TEXT("MoveForward"), this, &AMarsCharacter::MoveForward);
	PlayerInputComponent->BindAxis(TEXT("MoveRight"), this, &AMarsCharacter::MoveRight);
	PlayerInputComponent->BindAxis(TEXT("Turn"), this, &AMarsCharacter::OnTurn);
	PlayerInputComponent->BindAxis(TEXT("LookUp"), this, &AMarsCharacter::OnLookUp);
	PlayerInputComponent->BindAction(TEXT("ToggleHUD"), IE_Pressed, this, &AMarsCharacter::OnToggleHUD);
	{
		// Older saved key maps predate the tactical map: make sure "Map" has a key (M).
		UInputSettings* InputSettings = GetMutableDefault<UInputSettings>();
		const TPair<FName, FKey> Required[] = { { TEXT("Map"), EKeys::M }, { TEXT("CameraView"), EKeys::V } };
		for (const TPair<FName, FKey>& R : Required)
		{
			TArray<FInputActionKeyMapping> Existing;
			InputSettings->GetActionMappingByName(R.Key, Existing);
			if (Existing.Num() == 0)
			{
				InputSettings->AddActionMapping(FInputActionKeyMapping(R.Key, R.Value), true);
			}
		}
	}
	PlayerInputComponent->BindAction(TEXT("Map"), IE_Pressed, this, &AMarsCharacter::OnToggleMap);
	PlayerInputComponent->BindAction(TEXT("WristDisplay"), IE_Pressed, this, &AMarsCharacter::OnWristDisplay);
	PlayerInputComponent->BindAction(TEXT("Waypoints"), IE_Pressed, this, &AMarsCharacter::OnToggleWaypoints);
	PlayerInputComponent->BindAction(TEXT("HelmetLamp"), IE_Pressed, this, &AMarsCharacter::OnToggleLamp);
	PlayerInputComponent->BindAction(TEXT("Inventory"), IE_Pressed, this, &AMarsCharacter::OnInventory);
	FInputActionBinding& PauseBinding = PlayerInputComponent->BindAction(TEXT("Pause"), IE_Pressed, this, &AMarsCharacter::OnPause);
	PauseBinding.bExecuteWhenPaused = true;

	PlayerInputComponent->BindAction(TEXT("Jump"), IE_Pressed, this, &ACharacter::Jump);
	PlayerInputComponent->BindAction(TEXT("Jump"), IE_Released, this, &ACharacter::StopJumping);
	PlayerInputComponent->BindAction(TEXT("Sprint"), IE_Pressed, this, &AMarsCharacter::OnSprintPressed);
	PlayerInputComponent->BindAction(TEXT("Sprint"), IE_Released, this, &AMarsCharacter::OnSprintReleased);
	PlayerInputComponent->BindAction(TEXT("Interact"), IE_Pressed, this, &AMarsCharacter::OnInteractPressed);
	PlayerInputComponent->BindAction(TEXT("Interact"), IE_Released, this, &AMarsCharacter::OnInteractReleased);
	PlayerInputComponent->BindAction(TEXT("PrimaryAction"), IE_Pressed, this, &AMarsCharacter::OnPrimaryPressed);
	PlayerInputComponent->BindAction(TEXT("PrimaryAction"), IE_Released, this, &AMarsCharacter::OnPrimaryReleased);
	PlayerInputComponent->BindAction(TEXT("SecondaryAction"), IE_Pressed, this, &AMarsCharacter::OnSecondaryPressed);
	PlayerInputComponent->BindAction(TEXT("Reload"), IE_Pressed, this, &AMarsCharacter::OnReloadPressed);
	PlayerInputComponent->BindAction(TEXT("EquipSlot1"), IE_Pressed, this, &AMarsCharacter::OnSlot1);
	PlayerInputComponent->BindAction(TEXT("EquipSlot2"), IE_Pressed, this, &AMarsCharacter::OnSlot2);
	PlayerInputComponent->BindAction(TEXT("EquipSlot3"), IE_Pressed, this, &AMarsCharacter::OnSlot3);
	PlayerInputComponent->BindAction(TEXT("EquipSlot4"), IE_Pressed, this, &AMarsCharacter::OnSlot4);
	PlayerInputComponent->BindAction(TEXT("EquipSlot5"), IE_Pressed, this, &AMarsCharacter::OnSlot5);
	PlayerInputComponent->BindAction(TEXT("EquipSlot6"), IE_Pressed, this, &AMarsCharacter::OnSlot6);
	PlayerInputComponent->BindAction(TEXT("Holster"), IE_Pressed, this, &AMarsCharacter::OnHolsterKey);
	PlayerInputComponent->BindAction(TEXT("UseO2Canister"), IE_Pressed, this, &AMarsCharacter::OnUseO2);
	PlayerInputComponent->BindAction(TEXT("UseMedication"), IE_Pressed, this, &AMarsCharacter::OnMedPressed);
	PlayerInputComponent->BindAction(TEXT("UseMedication"), IE_Released, this, &AMarsCharacter::OnMedReleased);
	PlayerInputComponent->BindAction(TEXT("DeployBeacon"), IE_Pressed, this, &AMarsCharacter::OnDeployBeacon);
	PlayerInputComponent->BindAction(TEXT("TalkToAria"), IE_Pressed, this, &AMarsCharacter::OnTalkToAria);
	PlayerInputComponent->BindAction(TEXT("Crouch"), IE_Pressed, this, &AMarsCharacter::OnCrouchToggle);
}

void AMarsCharacter::MoveForward(float Value)
{
	if (Value < 0.1f)
	{
		bLadderNeedRelease = false;   // W released: the ladder may be taken hold of again
	}
	// From the foot you take hold of a ladder by pushing W at it: standing in its shaft, facing the rungs.
	if (Value > 0.1f && !ActiveLadder.IsValid() && !bLadderNeedRelease && !bIsDead)
	{
		if (AMarsLadder* Near = LadderNearby.Get())
		{
			const FVector InVol = Near->ClimbVolume->GetComponentTransform().InverseTransformPosition(GetActorLocation());
			const bool bInShaft = FMath::Abs(InVol.Y) < Near->ClimbVolume->GetUnscaledBoxExtent().Y - 4.0f;
			const bool bFacing = FVector::DotProduct(FRotator(0.0f, GetControlRotation().Yaw, 0.0f).Vector(), -Near->GetActorForwardVector()) > 0.3f;
			if (bInShaft && bFacing)
			{
				GrabLadder(Near, false);
			}
		}
	}
	if (Value != 0.0f && !bIsDead)
	{
		if (const AMarsLadder* Ladder = ActiveLadder.Get())
		{
			// W carries you the way you got on (from the foot: up, from the top landing: down) and S the other way;
			// looking clearly up or down the shaft overrides. At the top landing / the foot, carrying on steps you off.
			const float Feet = GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
			const float Pitch = FRotator::NormalizeAxis(GetControlRotation().Pitch);
			const float Travel = Pitch < -40.0f ? -1.0f : (Pitch > 35.0f ? 1.0f : (bLadderFromTop ? -1.0f : 1.0f));
			const float V = Value * Travel;
			AddMovementInput(FVector::UpVector, V);
			if (V > 0.0f && Feet > Ladder->GetTopZ() - 15.0f)
			{
				AddMovementInput(Ladder->GetActorForwardVector(), V);
			}
			else if (V < 0.0f && Feet < Ladder->GetActorLocation().Z + 8.0f)
			{
				// Feet on the floor: off the ladder, standing. (Stepping backwards off it is not enough - in a tight
				// chute the wall behind you is closer than the edge of the climb zone.)
				LeaveLadder();
			}
			return;
		}
		AddMovementInput(FRotationMatrix(FRotator(0, GetControlRotation().Yaw, 0)).GetUnitAxis(EAxis::X), Value);
	}
}

void AMarsCharacter::UpdateLadder()
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (!Move || bIsDead)
	{
		return;
	}
	TArray<AActor*> Over;
	GetCapsuleComponent()->GetOverlappingActors(Over, AMarsLadder::StaticClass());
	AMarsLadder* Found = Over.Num() > 0 ? Cast<AMarsLadder>(Over[0]) : nullptr;
	LadderNearby = Found;
	if (!Found)
	{
		bLadderNeedExit = false;
	}
	if (Found && !ActiveLadder.IsValid())
	{
		// Walking into the hole at the top landing puts you on the ladder (going down). From the foot you take hold
		// by pushing W at the rungs (MoveForward) - merely standing in the climb zone, or crawling in through a side
		// hatch, does nothing (that used to grab you inside the hatch opening and ram you into its lintel).
		const float Feet = GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		if (Feet > Found->GetTopZ() - 40.0f && !bLadderNeedExit)
		{
			GrabLadder(Found, true);
		}
		if (Found->ClimbHeight > 0.0f && Feet < Found->GetActorLocation().Z + 60.0f)
		{
			MarsHints::Trigger(this, TEXT("Ladder"));   // first time you stand at a ladder's foot
		}
	}
	else if (!Found && ActiveLadder.IsValid())
	{
		UE_LOG(LogMarsSurvival, Log, TEXT("Ladder: off at feet %.0f"), GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - ActiveLadder->GetActorLocation().Z);
		ActiveLadder = nullptr;
		if (Move->MovementMode == MOVE_Flying)
		{
			Move->SetMovementMode(MOVE_Walking);
		}
	}
}

void AMarsCharacter::GrabLadder(AMarsLadder* Ladder, bool bFromTop)
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (!Ladder || !Move)
	{
		return;
	}
	if (bIsCrouched)
	{
		UnCrouch();
	}
	bLadderFromTop = bFromTop;
	ActiveLadder = Ladder;
	LadderLetGo = 0.0f;
	UE_LOG(LogMarsSurvival, Log, TEXT("Ladder: on at feet %.0f (top %.0f, from above %d)"),
		GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - Ladder->GetActorLocation().Z, Ladder->ClimbHeight, bFromTop ? 1 : 0);
	Move->SetMovementMode(MOVE_Flying);
	Move->Velocity = FVector::ZeroVector;
	Move->MaxFlySpeed = 150.0f;
	Move->BrakingDecelerationFlying = 1800.0f;
	MarsHints::Trigger(this, TEXT("Ladder"));
}

void AMarsCharacter::LeaveLadder()
{
	if (!ActiveLadder.IsValid())
	{
		return;
	}
	UE_LOG(LogMarsSurvival, Log, TEXT("Ladder: let go at feet %.0f"), GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - ActiveLadder->GetActorLocation().Z);
	ActiveLadder = nullptr;
	bLadderNeedExit = true;      // the top landing will not pull you back on until you have left the climb zone
	bLadderNeedRelease = true;   // and the foot not until you have let go of W
	LadderLetGo = 0.0f;
	if (GetCharacterMovement()->MovementMode == MOVE_Flying)
	{
		GetCharacterMovement()->SetMovementMode(MOVE_Falling);   // lands at once if the floor is right there
	}
}

void AMarsCharacter::MoveRight(float Value)
{
	if (ActiveLadder.IsValid() && FMath::Abs(Value) > 0.5f && !bIsDead)
	{
		// Holding A or D for a moment lets go of the ladder (the hint promises it; the cage is too tight to sidestep).
		LadderLetGo += GetWorld()->GetDeltaSeconds();
		if (LadderLetGo > 0.35f)
		{
			LeaveLadder();
		}
		return;
	}
	if (Value != 0.0f && !bIsDead)
	{
		AddMovementInput(FRotationMatrix(FRotator(0, GetControlRotation().Yaw, 0)).GetUnitAxis(EAxis::Y), Value);
	}
}

void AMarsCharacter::OnInteractPressed()
{
	if (IsInspecting())
	{
		EndInspect();
		return;
	}
	bInteractHeld = true;
	if (AActor* Target = FocusedActor.Get())
	{
		// Micro-feedback for every press: the hand meets hardware. Hatches, doors, crates and the rover take a heavy
		// latch and a lean of the body; panels and terminals a button tick and a small nod. Pickups have their own.
		if (!Target->IsA<AMarsPickup>())
		{
			const bool bHeavy = Target->IsA<AMarsBulkheadDoor>() || Target->IsA<AMarsVentHatch>() || Target->IsA<AMarsRoofHatch>()
				|| Target->IsA<AMarsCargoCrate>() || Target->IsA<AMarsTrackedRover>();
			if (AudioManager)
			{
				AudioManager->PlaySwitchClick(bHeavy ? 1 : 2, bHeavy ? 1.0f : 0.8f);
			}
			AddViewImpulse(bHeavy ? 1.3f : 0.45f, bHeavy ? 0.9f : 0.4f);
			InteractFlash = 1.0f;
		}
		IMarsInteractable::Execute_Interact(Target, this);
		// Any station can be a story beat: "Used_DiagnosticScannerBed", "Used_RtgCoreStation", ...
		UMarsNarrativeDirector::Report(this, FName(*(TEXT("Used_") + Target->GetClass()->GetName())));
	}
}

void AMarsCharacter::OnInteractReleased() { bInteractHeld = false; }
void AMarsCharacter::OnPrimaryPressed()
{
	if (IsInspecting()) { EndInspect(); return; }
	if (bIsDead) { return; }
	if (EquippedItem) { EquippedItem->StartPrimary(); return; }
	// Empty hands: left click works like E on whatever you are looking at (terminals, pickups, switches).
	OnInteractPressed();
}

void AMarsCharacter::OnPrimaryReleased()
{
	if (EquippedItem) { EquippedItem->StopPrimary(); return; }
	OnInteractReleased();
}
void AMarsCharacter::OnSecondaryPressed() { if (EquippedItem && !bIsDead) { EquippedItem->StartSecondary(); } }
void AMarsCharacter::OnReloadPressed() { if (EquippedItem && !bIsDead) { EquippedItem->Reload(); } }

void AMarsCharacter::UseBeltSlot(int32 Index)
{
	if (!BeltSlots.IsValidIndex(Index))
	{
		return;
	}
	const EMarsItemType Type = BeltSlots[Index].ItemType;
	if (UMarsItemLibrary::IsEquippable(Type))
	{
		EquipItem(Type);
		return;
	}
	// Consumable slots; the food slot falls back to Chlorella paste.
	if (Type == EMarsItemType::FoodRation && !Inventory->HasItem(Type) && Inventory->HasItem(EMarsItemType::ChlorellaPaste))
	{
		UseConsumable(EMarsItemType::ChlorellaPaste);
		return;
	}
	if (Type == EMarsItemType::None)
	{
		return;
	}
	UseInventoryItem(Type);
}

TArray<EMarsItemType> AMarsCharacter::GetCarriedMedications() const
{
	TArray<EMarsItemType> Meds;
	for (const EMarsItemType T : { EMarsItemType::MethyleneBlueCartridge, EMarsItemType::IodinePills, EMarsItemType::NeuroAntitoxin, EMarsItemType::Amifostine, EMarsItemType::AntiParasiticSerum })
	{
		if (Inventory->HasItem(T))
		{
			Meds.Add(T);
		}
	}
	return Meds;
}

FString AMarsCharacter::GetSelectedMedicationLabel() const
{
	if (!Inventory->HasItem(SelectedMedication))
	{
		const TArray<EMarsItemType> Meds = GetCarriedMedications();
		if (Meds.Num() == 0)
		{
			return TEXT("EMPTY");
		}
		return FString::Printf(TEXT("%s x%d"), *UMarsItemLibrary::GetItemName(Meds[0]).ToString().ToUpper(), Inventory->GetItemCount(Meds[0]));
	}
	return FString::Printf(TEXT("%s x%d"), *UMarsItemLibrary::GetItemName(SelectedMedication).ToString().ToUpper(), Inventory->GetItemCount(SelectedMedication));
}

void AMarsCharacter::OnMedPressed()
{
	MedPressTime = GetWorld()->GetRealTimeSeconds();
}

void AMarsCharacter::OnMedReleased()
{
	const TArray<EMarsItemType> Meds = GetCarriedMedications();
	if (Meds.Num() == 0)
	{
		ShowNotification(FText::FromString(TEXT("MED-KIT EMPTY - USE THE BIOPRINTER")), 2.0f);
		return;
	}
	if (!Meds.Contains(SelectedMedication))
	{
		SelectedMedication = Meds[0];
	}

	const bool bHold = GetWorld()->GetRealTimeSeconds() - MedPressTime >= 0.45;
	if (bHold)
	{
		UseConsumable(SelectedMedication);
	}
	else
	{
		const int32 Index = Meds.IndexOfByKey(SelectedMedication);
		SelectedMedication = Meds[(Index + 1) % Meds.Num()];
		if (AudioManager)
		{
			AudioManager->PlayUIBeep(1.1f);
		}
	}
}

void AMarsCharacter::OnUseO2()
{
	if (!Inventory->HasItem(EMarsItemType::O2Canister))
	{
		ShowNotification(FText::FromString(TEXT("NO O2 CANISTER")), 2.0f);
		return;
	}
	UseConsumable(EMarsItemType::O2Canister);
}

// ----------------------------------------------------------------------------
// Equipment / consumables
// ----------------------------------------------------------------------------

void AMarsCharacter::EquipItem(EMarsItemType ItemType)
{
	if (bIsDead || HandsFull())
	{
		return;
	}
	if (EquippedItem && EquippedItem->ItemType == ItemType)
	{
		Holster();
		return;
	}
	if (!Inventory->HasItem(ItemType))
	{
		ShowNotification(FText::FromString(FString::Printf(TEXT("NO %s ON BELT"), *UMarsItemLibrary::GetItemName(ItemType).ToString().ToUpper())), 2.0f);
		return;
	}
	const TSubclassOf<AMarsEquipment>* ClassPtr = EquipmentClasses.Find(ItemType);
	if (!ClassPtr || !*ClassPtr)
	{
		return;
	}

	Holster();
	TObjectPtr<AMarsEquipment>* Existing = SpawnedEquipment.Find(ItemType);
	AMarsEquipment* Item = Existing ? Existing->Get() : nullptr;
	if (!Item)
	{
		FActorSpawnParameters Params;
		Params.Owner = this;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Item = GetWorld()->SpawnActor<AMarsEquipment>(*ClassPtr, GetActorTransform(), Params);
		SpawnedEquipment.Add(ItemType, Item);
	}
	if (Item)
	{
		Item->OnEquipped(this);
		EquippedItem = Item;
		if (AudioManager)
		{
			AudioManager->PlayRatchet();
		}
	}
}

void AMarsCharacter::Holster()
{
	if (EquippedItem)
	{
		EquippedItem->OnUnequipped();
		EquippedItem = nullptr;
	}
}

bool AMarsCharacter::UseConsumable(EMarsItemType ItemType)
{
	if (HandsFull())
	{
		return false;
	}
	if (bIsDead || !Inventory->HasItem(ItemType))
	{
		ShowNotification(FText::FromString(FString::Printf(TEXT("NO %s"), *UMarsItemLibrary::GetItemName(ItemType).ToString().ToUpper())), 2.0f);
		return false;
	}

	FString Message;
	switch (ItemType)
	{
	case EMarsItemType::O2Canister:
		if (Suit->IsSuitDonned())
		{
			if (Suit->RefillO2(O2CanisterLiters) <= 0.0f)
			{
				ShowNotification(FText::FromString(TEXT("SUIT O2 ALREADY FULL")), 2.0f);
				return false;
			}
			Message = TEXT("SUIT O2 TANK REFILLED");
		}
		else
		{
			Biometrics->AdministerSupplementalO2(0.75f);
			Message = TEXT("SUPPLEMENTAL O2 MASK (FiO2 60%)");
		}
		break;
	case EMarsItemType::MethyleneBlueCartridge: Biometrics->AdministerMethyleneBlue(); Message = TEXT("METHYLENE BLUE 1% IV INJECTED"); AMarsTutorialManager::Report(this, TEXT("MBInjected")); break;
	case EMarsItemType::IodinePills:            Biometrics->AdministerIodine(); Message = TEXT("POTASSIUM IODIDE TAKEN"); break;
	case EMarsItemType::NeuroAntitoxin:         Biometrics->AdministerNeuroAntitoxin(); Message = TEXT("NEURO-ANTITOXIN INJECTED"); break;
	case EMarsItemType::Amifostine:             Biometrics->AdministerAmifostine(); Message = TEXT("AMIFOSTINE AUTO-INJECTOR USED"); break;
	case EMarsItemType::AntiParasiticSerum:
		// Knocks the parasite load down hard and calms the nervous system the alkaloid has been hijacking.
		Biometrics->ExtremophileBioLoad = FMath::Max(Biometrics->ExtremophileBioLoad - 0.35f, 0.0f);
		Biometrics->PsychosomaticTrauma = FMath::Max(Biometrics->PsychosomaticTrauma - 0.3f, 0.0f);
		Biometrics->AdministerNeuroAntitoxin();
		Message = TEXT("ANTI-PARASITIC SERUM INJECTED - PARASITE LOAD FALLING");
		break;
	case EMarsItemType::WaterPouch:             Biometrics->Drink(0.35f); Message = TEXT("DRANK WATER POUCH"); break;
	case EMarsItemType::FoodRation:             Biometrics->Eat(0.4f); Message = TEXT("ATE A RATION"); break;
	case EMarsItemType::ChlorellaPaste:         Biometrics->Eat(0.2f); Biometrics->Drink(0.05f); Message = TEXT("ATE CHLORELLA PASTE (bitter)"); break;
	default:
		return false;
	}

	Inventory->RemoveItem(ItemType, 1);
	ShowNotification(FText::FromString(Message), 2.5f);
	if (AudioManager)
	{
		AudioManager->PlaySealantHiss();
	}
	// Story beats can ask for "take your iodide", "eat something", "inject the serum"...
	if (const UEnum* ItemEnum = StaticEnum<EMarsItemType>())
	{
		UMarsNarrativeDirector::Report(this, FName(*(TEXT("Took_") + ItemEnum->GetNameStringByValue(static_cast<int64>(ItemType)))));
	}
	if (Biometrics)
	{
		Biometrics->NotifyTreatment();
	}
	return true;
}

void AMarsCharacter::OnDeployBeacon()
{
	if (bIsDead || !BeaconClass || HandsFull())
	{
		return;
	}
	if (CurrentModule.IsValid())
	{
		ShowNotification(FText::FromString(TEXT("BEACONS ARE FOR SURFACE USE")), 2.0f);
		return;
	}
	if (!Inventory->RemoveItem(EMarsItemType::SurfaceBeacon, 1))
	{
		ShowNotification(FText::FromString(TEXT("NO BEACONS LEFT")), 2.0f);
		return;
	}

	const FVector Location = GetActorLocation() + GetActorForwardVector() * 80.0f - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	if (ASurfaceBeacon* Beacon = GetWorld()->SpawnActor<ASurfaceBeacon>(BeaconClass, Location, FRotator::ZeroRotator, Params))
	{
		Beacon->BeaconLabel = FString::Printf(TEXT("BCN-%02d"), KnownBeacons.Num() + 1);
		RegisterBeacon(Beacon);
		ShowNotification(FText::FromString(FString::Printf(TEXT("BEACON %s DEPLOYED"), *Beacon->BeaconLabel)), 2.0f);
	}
}

void AMarsCharacter::RegisterBeacon(ASurfaceBeacon* Beacon)
{
	if (Beacon)
	{
		KnownBeacons.AddUnique(Beacon);
	}
}

TArray<ASurfaceBeacon*> AMarsCharacter::GetKnownBeacons() const
{
	TArray<ASurfaceBeacon*> Result;
	for (const TWeakObjectPtr<ASurfaceBeacon>& B : KnownBeacons)
	{
		if (B.IsValid())
		{
			Result.Add(B.Get());
		}
	}
	return Result;
}

void AMarsCharacter::OnTalkToAria()
{
	if (bIsDead)
	{
		return;
	}
	// T opens the conversation terminal: type anything, A.R.I.A. answers out loud.
	if (AMarsGameMode* GM = GetWorld()->GetAuthGameMode<AMarsGameMode>())
	{
		GM->OpenAriaTerminal();
	}
}

void AMarsCharacter::MarsAria(const FString& Text)
{
	AMarsGameMode* GM = GetWorld()->GetAuthGameMode<AMarsGameMode>();
	if (!GM)
	{
		return;
	}
	GM->OpenAriaTerminal();
	if (UMarsAriaTerminalWidget* Terminal = GM->GetAriaTerminal(); Terminal && !Text.IsEmpty())
	{
		Terminal->DevSend(Text.Replace(TEXT("+"), TEXT(" ")));
	}
}

void AMarsCharacter::MarsAriaProbe()
{
	if (UAriaSubsystem* Aria = GetWorld()->GetSubsystem<UAriaSubsystem>())
	{
		Aria->DevProbeDialogue();
	}
}

void AMarsCharacter::MarsEpilogue(int32 Page)
{
	if (AMarsGameMode* GM = GetWorld()->GetAuthGameMode<AMarsGameMode>())
	{
		if (UMarsEpilogueWidget* Epilogue = GM->GetEpilogue())
		{
			Epilogue->DevShowPage(Page);
		}
		else
		{
			GM->DevShowEpilogue();
		}
	}
}

void AMarsCharacter::ShowNotification(const FText& Text, float DurationSeconds)
{
	FMarsNotification Notification;
	Notification.Text = Text;
	Notification.RemainingSeconds = DurationSeconds;
	Notifications.Add(Notification);
	if (Notifications.Num() > 5)
	{
		Notifications.RemoveAt(0);
	}
}

void AMarsCharacter::ShowPanel(const FString& Text, float DurationSeconds)
{
	PanelText = Text;
	PanelRemaining = DurationSeconds;
}

void AMarsCharacter::MarsEquip(int32 Slot)
{
	UseBeltSlot(Slot - 1);
}

void AMarsCharacter::MarsSetStage(int32 Stage)
{
	static const float MetHb[] = { 2.0f, 6.0f, 15.0f, 30.0f, 50.0f };
	static const float Injury[] = { 20.0f, 80.0f, 200.0f, 500.0f, 800.0f };
	static const float Bio[] = { 0.05f, 0.2f, 0.5f, 0.75f, 0.9f };
	const int32 S = FMath::Clamp(Stage, 0, 4);
	Biometrics->MethemoglobinPercentage = MetHb[S];
	Biometrics->RadiationInjuryMsv = Injury[S];
	Biometrics->ExtremophileBioLoad = Bio[S];
	Biometrics->PerchlorateBodyBurdenMg = S >= 2 ? 400.0f : 150.0f;
	ShowNotification(FText::FromString(FString::Printf(TEXT("[DEV] DISEASE STAGE -> %d"), S)), 2.0f);
}

void AMarsCharacter::MarsTurn(float Yaw)
{
	if (Controller)
	{
		Controller->SetControlRotation(FRotator(0.0f, Yaw, 0.0f));
	}
}

void AMarsCharacter::MarsStoryStep(int32 Index)
{
	if (UMarsNarrativeDirector* Story = UMarsNarrativeDirector::Get(this))
	{
		Story->SetStepIndex(Index);
		ShowNotification(FText::FromString(FString::Printf(TEXT("STORY STEP %d: %s"), Index, *Story->GetObjectiveText())), 3.0f);
	}
}

void AMarsCharacter::MarsVentAmbush()
{
	TActorIterator<AMarsVentHatch> It(GetWorld());
	if (!It)
	{
		return;
	}
	AMarsVentHatch* Hatch = *It;
	// Crouched just inside the shaft, facing along it.
	Crouch();
	SetActorLocation(Hatch->GetActorTransform().TransformPosition(FVector(Hatch->InnerDepth + 70.0f, 0.0f, 60.0f)), false, nullptr, ETeleportType::TeleportPhysics);
	if (Controller)
	{
		Controller->SetControlRotation(FRotator(-4.0f, Hatch->GetActorRotation().Yaw, 0.0f));
	}
	TWeakObjectPtr<AMarsVentHatch> WeakHatch(Hatch);
	FTimerHandle Later;
	GetWorldTimerManager().SetTimer(Later, FTimerDelegate::CreateWeakLambda(this, [WeakHatch]()
	{
		if (AMarsVentHatch* H = WeakHatch.Get())
		{
			H->StartAmbush();
		}
	}), 0.6f, false);
}

void AMarsCharacter::MarsVentFault(int32 Fault)
{
	AMarsVentHatch* Nearest = nullptr;
	float Best = 1e12f;
	for (TActorIterator<AMarsVentHatch> It(GetWorld()); It; ++It)
	{
		const float D = FVector::DistSquared(It->GetActorLocation(), GetActorLocation());
		if (D < Best)
		{
			Best = D;
			Nearest = *It;
		}
	}
	if (Nearest)
	{
		Nearest->SetFault(static_cast<EMarsVentFault>(FMath::Clamp(Fault, 0, 3)));
	}
}

void AMarsCharacter::MarsVentView(int32 Index, int32 Side)
{
	int32 i = 0;
	for (TActorIterator<AMarsVentHatch> It(GetWorld()); It; ++It, ++i)
	{
		if (i != Index)
		{
			continue;
		}
		const FTransform Xf = It->GetActorTransform();
		const bool bShaft = Side != 0;
		if (bShaft)
		{
			Crouch();
		}
		// Room side: 1.9 m out, a little off-axis so the button panel shows. Shaft side: crouched 1.6 m in.
		const FVector Stand = Xf.TransformPosition(bShaft ? FVector(It->InnerDepth + 160.0f, -15.0f, 60.0f) : FVector(-It->OuterDepth - 190.0f, -40.0f, 100.0f));
		const FVector Target = Xf.TransformPosition(FVector(0.0f, bShaft ? 10.0f : 20.0f, 70.0f));
		SetActorLocation(Stand, false, nullptr, ETeleportType::TeleportPhysics);
		if (Controller)
		{
			Controller->SetControlRotation((Target - (Stand + FVector(0, 0, bShaft ? 30.0f : 60.0f))).Rotation());
		}
		return;
	}
}

void AMarsCharacter::MarsResetHints()
{
	MarsHints::ResetAll();
	ShowNotification(FText::FromString(TEXT("A.R.I.A. HINTS RESET")), 2.0f);
}

void AMarsCharacter::MarsVoiceSamples()
{
	// One operational update, one piece of history, banter, a goodnight and an alarm: rendered with the old flat
	// delivery and with the human delivery pass, so the difference can be heard outside the game. (In game the
	// warm in-room mix is added on top.)
	static const TCHAR* const Lines[] =
	{
		TEXT("Morning, David. Oxygen is at ninety-six percent, the scrubbers are happy, and the dust storm moved east overnight. Nothing to worry about today."),
		TEXT("In 1965 Alexei Leonov's suit ballooned on the first spacewalk and he couldn't get back in. He let air out of his own suit, a little at a time, and squeezed through. Slow hands. That's the trick."),
		TEXT("Are you flirting with the station computer? Bold move, hitting on the one who controls your air. Keep going... I'm taking notes."),
		TEXT("Goodnight, Dave. I'll keep the lights on. Sleep well, okay?"),
		TEXT("Pressure drop in sector four! Get to the airlock - now. I've got you."),
	};
	const FString Dir = FPaths::ProjectSavedDir() / TEXT("VoiceSamples");
	IFileManager::Get().MakeDirectory(*Dir, true);
	auto WriteWav = [](const FString& Path, const TArray<float>& Pcm, int32 Rate)
	{
		TArray<uint8> Bytes;
		const int32 DataBytes = Pcm.Num() * 2;
		auto Put32 = [&Bytes](uint32 V) { for (int32 b = 0; b < 4; ++b) { Bytes.Add(static_cast<uint8>((V >> (8 * b)) & 0xFF)); } };
		auto Put16 = [&Bytes](uint16 V) { Bytes.Add(static_cast<uint8>(V & 0xFF)); Bytes.Add(static_cast<uint8>(V >> 8)); };
		auto PutTag = [&Bytes](const char* Tag) { for (int32 b = 0; b < 4; ++b) { Bytes.Add(static_cast<uint8>(Tag[b])); } };
		PutTag("RIFF"); Put32(36 + DataBytes); PutTag("WAVE");
		PutTag("fmt "); Put32(16); Put16(1); Put16(1); Put32(static_cast<uint32>(Rate)); Put32(static_cast<uint32>(Rate) * 2); Put16(2); Put16(16);
		PutTag("data"); Put32(DataBytes);
		for (const float S : Pcm)
		{
			Put16(static_cast<uint16>(static_cast<int16>(FMath::Clamp(S, -1.0f, 1.0f) * 32000.0f)));
		}
		return FFileHelper::SaveArrayToFile(Bytes, *Path);
	};
	for (int32 i = 0; i < static_cast<int32>(UE_ARRAY_COUNT(Lines)); ++i)
	{
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			FMarsSpeechRequest Request;
			Request.Text = Lines[i];
			Request.bFemale = true;
			Request.PreferredVoice = TEXT("Zira");
			Request.Pitch = -2;
			Request.Rate = Pass == 0 ? -2 : -1;
			Request.bWarm = true;
			Request.Expressiveness = Pass == 0 ? 0.0f : 1.0f;
			if (Pass == 1)
			{
				Request.Pitch = -3;          // the current rich, warm profile (see UAriaVoiceComponent)
				Request.Depth = 0.6f;
				Request.Breathiness = 0.5f;
			}
			Request.Seed = 1234u + static_cast<uint32>(i);
			TArray<float> Pcm;
			int32 Rate = 22050;
			if (!MarsSpeech::Render(Request, Pcm, Rate))
			{
				UE_LOG(LogMarsSurvival, Warning, TEXT("VOICE SAMPLE %d/%s: render failed"), i + 1, Pass == 0 ? TEXT("before") : TEXT("after"));
				continue;
			}
			const FString Path = Dir / FString::Printf(TEXT("aria_%d_%s.wav"), i + 1, Pass == 0 ? TEXT("before") : TEXT("after"));
			const bool bSaved = WriteWav(Path, Pcm, Rate);
			UE_LOG(LogMarsSurvival, Display, TEXT("VOICE SAMPLE %d/%s: %.2f s %s"), i + 1, Pass == 0 ? TEXT("before") : TEXT("after"),
				Pcm.Num() / static_cast<float>(FMath::Max(Rate, 1)), bSaved ? *Path : TEXT("(not saved)"));
		}
		FString Escaped = MarsSpeech::PrepareText(FString(Lines[i]).Replace(TEXT("..."), TEXT(" … ")).Replace(TEXT(" - "), TEXT(" — ")));
		UE_LOG(LogMarsSurvival, Display, TEXT("VOICE XML %d: %s"), i + 1, *MarsSpeech::BuildProsodyXml(Escaped, 1.0f, true, 1234u + static_cast<uint32>(i)));
	}
	ShowNotification(FText::FromString(TEXT("VOICE SAMPLES WRITTEN TO SAVED/VOICESAMPLES")), 3.0f);
}

AMarsBaseModule* AMarsCharacter::FindModuleByName(const FString& Part) const
{
	AMarsBaseModule* Best = nullptr;
	for (TActorIterator<AMarsBaseModule> It(GetWorld()); It; ++It)
	{
		if (It->GetModuleName().Contains(Part) && (!Best || It->GetModuleName().Len() < Best->GetModuleName().Len()))
		{
			Best = *It;
		}
	}
	return Best;
}

void AMarsCharacter::MarsGoTo(const FString& Module, float X, float Y, float Yaw, float Pitch)
{
	if (const AMarsBaseModule* M = FindModuleByName(Module))
	{
		SetActorLocation(M->GetActorTransform().TransformPosition(FVector(X, Y, 100.0f)), false, nullptr, ETeleportType::TeleportPhysics);
		if (Controller)
		{
			Controller->SetControlRotation(FRotator(Pitch, M->GetActorRotation().Yaw + Yaw, 0.0f));
		}
	}
}

void AMarsCharacter::MarsUse(float HoldSeconds)
{
	UpdateInteractionFocus();
	OnInteractPressed();
	FTimerHandle Release;
	GetWorldTimerManager().SetTimer(Release, FTimerDelegate::CreateWeakLambda(this, [this]() { OnInteractReleased(); }), FMath::Max(HoldSeconds, 0.05f), false);
}

void AMarsCharacter::MarsFeedGhost(int32 Feed)
{
	for (TActorIterator<AMarsCctvBank> It(GetWorld()); It; ++It)
	{
		It->SpawnFeedGhost(Feed);
		return;
	}
}

void AMarsCharacter::MarsPause()
{
	if (AMarsGameMode* GM = GetWorld()->GetAuthGameMode<AMarsGameMode>())
	{
		GM->TogglePauseMenu();
	}
}

void AMarsCharacter::MarsDrop(float HeightCm)
{
	SetActorLocation(GetActorLocation() + FVector(0.0f, 0.0f, FMath::Clamp(HeightCm, 10.0f, 2000.0f)), false, nullptr, ETeleportType::TeleportPhysics);
	GetCharacterMovement()->SetMovementMode(MOVE_Falling);
	UE_LOG(LogMarsSurvival, Log, TEXT("MarsDrop %.0f cm from %s"), HeightCm, *GetActorLocation().ToCompactString());
}

void AMarsCharacter::MarsDoseSpike(float MsvPerHour)
{
	HazardDoseRateMsvPerHour = FMath::Max(MsvPerHour, 0.0f);
	UE_LOG(LogMarsSurvival, Log, TEXT("MarsDoseSpike: hazard dose rate %.1f mSv/h"), HazardDoseRateMsvPerHour);
}

void AMarsCharacter::MarsMinigame(int32 Game)
{
	if (AMarsGameMode* GM = GetWorld()->GetAuthGameMode<AMarsGameMode>())
	{
		static const TCHAR* Titles[] = { TEXT("BIO-DOME  //  WATER THE FLOWERS"), TEXT("TREADMILL  //  CARDIO CONDITIONING"), TEXT("MED-BAY SYNTHESIZER  //  ANTI-PARASITIC SERUM"),
			TEXT("COMM RELAY  //  REWIRE THE TRANSCEIVER"), TEXT("XENOLAB GLOVEBOX  //  UNPACK THE ICE CORE"), TEXT("MED-BAY  //  BIOMETRIC SCAN") };
		const int32 Index = FMath::Clamp(Game, 0, static_cast<int32>(UE_ARRAY_COUNT(Titles)) - 1);
		GM->OpenMinigame(static_cast<EMarsMinigame>(Index), Titles[Index], [](bool bSuccess)
		{
			UE_LOG(LogMarsSurvival, Log, TEXT("Dev minigame finished: %s"), bSuccess ? TEXT("success") : TEXT("aborted"));
		});
	}
}

void AMarsCharacter::MarsCctv(int32 Camera)
{
	AMarsGameMode* GM = GetWorld()->GetAuthGameMode<AMarsGameMode>();
	for (TActorIterator<AMarsCctvBank> It(GetWorld()); It && GM; ++It)
	{
		if (!GM->GetCctv())
		{
			GM->OpenCctv(*It);
		}
		if (UMarsCctvWidget* Screen = GM->GetCctv())
		{
			Screen->DevSelect(FMath::Clamp(Camera, 1, It->GetFeedCount()) - 1);
		}
		return;
	}
}

void AMarsCharacter::MarsCarry(const FString& Item, int32 bCrated)
{
	const int64 Value = StaticEnum<EMarsItemType>()->GetValueByNameString(Item);
	if (Value == INDEX_NONE)
	{
		UE_LOG(LogMarsSurvival, Warning, TEXT("MarsCarry: unknown item '%s'"), *Item);
		return;
	}
	if (IsCarrying())
	{
		EndCarry();
	}
	BeginCarry(static_cast<EMarsItemType>(Value), bCrated != 0);
}

void AMarsCharacter::MarsLookAt(const FString& ClassPart, int32 Index, float Distance)
{
	int32 Seen = 0;
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		AActor* Target = *It;
		if (Target == this || !Target->GetClass()->GetName().Contains(ClassPart) || Seen++ < Index)
		{
			continue;
		}
		FVector Origin;
		FVector Extent;
		Target->GetActorBounds(true, Origin, Extent);
		const float D = Distance > 0.0f ? Distance : FMath::Clamp(Extent.Size2D() * 1.7f + 60.0f, 110.0f, 420.0f);
		// Most props sit with their origin on the floor; wall- and table-mounted ones (keepsakes) do not, so each
		// candidate spot finds its own floor with a short trace down.
		const float TargetZ = Target->GetActorLocation().Z;
		// Try its front, back and sides; stand where nothing blocks the view (and not inside a wall).
		const FVector Dirs[4] = { Target->GetActorForwardVector(), -Target->GetActorForwardVector(), Target->GetActorRightVector(), -Target->GetActorRightVector() };
		FCollisionQueryParams Params(SCENE_QUERY_STAT(DevLookAt), false, this);
		Params.AddIgnoredActor(Target);
		FVector Stand = FVector::ZeroVector;
		bool bClear = false;
		for (int32 i = 0; i < static_cast<int32>(UE_ARRAY_COUNT(Dirs)) && !bClear; ++i)
		{
			FVector Candidate = Origin + Dirs[i].GetSafeNormal2D() * D;
			FHitResult Floor;
			const float TopZ = FMath::Max(Origin.Z, TargetZ) + 30.0f;
			const float FloorZ = GetWorld()->LineTraceSingleByChannel(Floor, FVector(Candidate.X, Candidate.Y, TopZ), FVector(Candidate.X, Candidate.Y, TopZ - 450.0f), ECC_Pawn, Params)
				? Floor.ImpactPoint.Z : TargetZ;
			Candidate.Z = FloorZ + 100.0f;
			FHitResult Hit;
			const bool bBlocked = GetWorld()->LineTraceSingleByChannel(Hit, Candidate + FVector(0, 0, 64.0f), Origin, ECC_Visibility, Params);
			// Blocking only: every module's interior trigger volume overlaps pawns, which is not "inside a wall".
			const bool bInside = GetWorld()->OverlapBlockingTestByChannel(Candidate, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(30.0f, 80.0f), Params);
			bClear = !bBlocked && !bInside;
			if (i == 0 || bClear)
			{
				Stand = Candidate;
			}
		}
		SetActorLocation(Stand, false, nullptr, ETeleportType::TeleportPhysics);
		if (AController* PC = GetController())
		{
			const FVector Eye = Stand + FVector(0, 0, 64.0f);
			PC->SetControlRotation((Origin - Eye).Rotation());
		}
		UE_LOG(LogMarsSurvival, Log, TEXT("MarsLookAt: %s at %.0f cm (target %s, bounds %s +- %s, standing at %s)"), *Target->GetName(), D,
			*Target->GetActorLocation().ToCompactString(), *Origin.ToCompactString(), *Extent.ToCompactString(), *Stand.ToCompactString());
		return;
	}
	UE_LOG(LogMarsSurvival, Warning, TEXT("MarsLookAt: no actor #%d matching '%s'"), Index, *ClassPart);
}

void AMarsCharacter::MarsHatch(const FString& Item)
{
	for (TActorIterator<AMarsTrackedRover> It(GetWorld()); It; ++It)
	{
		AMarsTrackedRover* Rover = *It;
		const int64 Value = Item.IsEmpty() ? INDEX_NONE : StaticEnum<EMarsItemType>()->GetValueByNameString(Item);
		if (Value != INDEX_NONE)
		{
			Rover->AddCargo(static_cast<EMarsItemType>(Value), 1);
		}
		// Behind the rover, facing its rear hatch.
		const FTransform Xf = Rover->GetActorTransform();
		SetActorLocation(Xf.TransformPosition(FVector(-470.0f, 0.0f, 0.0f)), false, nullptr, ETeleportType::TeleportPhysics);
		if (AController* PC = GetController())
		{
			PC->SetControlRotation(FRotator(-16.0f, Xf.Rotator().Yaw, 0.0f));
		}
		// Same path as pressing E there: at the rear the rover's interaction works the hatch.
		IMarsInteractable::Execute_Interact(Rover, this);
		return;
	}
}

void AMarsCharacter::MarsMorale(const FString& Trigger)
{
	if (UAriaSubsystem* Aria = GetWorld()->GetSubsystem<UAriaSubsystem>())
	{
		Aria->DevMorale(Trigger);
	}
}

void AMarsCharacter::MarsDisturb(int32 Kind)
{
	if (UMarsDirector* Base = UMarsDirector::Get(this))
	{
		Base->DevDisturb(Kind);
	}
}

void AMarsCharacter::MarsTension()
{
	const UMarsDirector* Base = UMarsDirector::Get(this);
	UE_LOG(LogMarsSurvival, Log, TEXT("MarsTension: base %s | cramped %.2f dread %.2f fov -%.1f%s | panic %.2f | in %s"),
		Base ? *Base->DescribeState() : TEXT("(no director)"),
		Claustrophobia ? Claustrophobia->GetCramped01() : 0.0f, Claustrophobia ? Claustrophobia->GetDread01() : 0.0f,
		Claustrophobia ? Claustrophobia->GetFovNarrowing() : 0.0f, Claustrophobia && Claustrophobia->IsSteadying() ? TEXT(" steadying") : TEXT(""),
		Biometrics ? Biometrics->PanicLevel : 0.0f, CurrentModule.IsValid() ? *CurrentModule->GetModuleName() : TEXT("(outside)"));
}

void AMarsCharacter::MarsDoffSuit()
{
	if (Suit && Suit->IsSuitDonned())
	{
		Suit->DoffSuit();
	}
}

void AMarsCharacter::MarsSkipTutorial()
{
	if (AMarsTutorialManager* Tut = AMarsTutorialManager::Get(this))
	{
		Tut->SkipTutorial();
	}
}

void AMarsCharacter::MarsSetHour(float Hour)
{
	if (UMarsEnvironmentSubsystem* Env = GetWorld()->GetSubsystem<UMarsEnvironmentSubsystem>())
	{
		const float Now = Env->GetLocalSolarTimeHours();
		const float Skip = FMath::Fmod(Hour - Now + 24.0f, 24.0f);
		Env->SkipHours(Skip);
	}
}

void AMarsCharacter::MarsEncounter()
{
	if (UMarsNarrativeDirector* Story = UMarsNarrativeDirector::Get(this))
	{
		Story->ForceEncounter();
	}
}

void AMarsCharacter::MarsFire()
{
	if (EquippedItem)
	{
		EquippedItem->StartPrimary();
		EquippedItem->StopPrimary();
	}
}

void AMarsCharacter::MarsHoldFire(float Seconds)
{
	if (!EquippedItem)
	{
		return;
	}
	EquippedItem->StartPrimary();
	TWeakObjectPtr<AMarsEquipment> Item = EquippedItem;
	FTimerHandle Handle;
	GetWorldTimerManager().SetTimer(Handle, [Item]()
	{
		if (Item.IsValid())
		{
			Item->StopPrimary();
		}
	}, FMath::Max(Seconds, 0.1f), false);
}

void AMarsCharacter::MarsPlayLog(const FString& Tag)
{
	const FName TagName(*Tag.Replace(TEXT("-"), TEXT("_")));
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		if (It->ActorHasTag(TagName) && It->Implements<UMarsInteractable>())
		{
			IMarsInteractable::Execute_Interact(*It, this);
			return;
		}
	}
}

void AMarsCharacter::MarsRoverTo(const FString& Args)
{
	// "MarsRoverTo <tag> [standoff cm]": the exec parser hands the whole remainder to the last string parameter.
	FString Tag = Args.TrimStartAndEnd();
	FString StandoffText;
	Tag.Split(TEXT(" "), &Tag, &StandoffText);
	const float Standoff = FMath::Max(FCString::Atof(*StandoffText), 0.0f);

	AActor* Site = nullptr;
	const FName TagName(*Tag.Replace(TEXT("-"), TEXT("_")));
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		if (It->ActorHasTag(TagName))
		{
			Site = *It;
			break;
		}
	}
	for (TActorIterator<AMarsTrackedRover> It(GetWorld()); It && Site; ++It)
	{
		FVector At = Site->GetActorLocation() + FVector(-900.0f, 0.0f, 260.0f);
		if (Standoff > 0.0f)
		{
			// Park that far west of the site's solid footprint, on the ground, facing it (for media shots).
			FVector Origin, Extent;
			Site->GetActorBounds(true, Origin, Extent);
			At = FVector(Origin.X - Extent.X - Standoff, Origin.Y, Origin.Z + Extent.Z + 2000.0f);
			FHitResult Ground;
			FCollisionQueryParams Params(SCENE_QUERY_STAT(DevRoverTo), false, this);
			Params.AddIgnoredActor(*It);
			if (GetWorld()->LineTraceSingleByChannel(Ground, At, At - FVector(0.0f, 0.0f, Extent.Z * 2.0f + 40000.0f), ECC_Visibility, Params))
			{
				At.Z = Ground.ImpactPoint.Z + 260.0f;
			}
		}
		It->PlaceRover(FTransform(FRotator(0.0f, 0.0f, 0.0f), At));
		SetActorLocation(At + FVector(0.0f, -400.0f, 0.0f), false, nullptr, ETeleportType::TeleportPhysics);
		break;
	}
}

void AMarsCharacter::MarsSpawnPhantom()
{
	const FVector Forward = FRotator(0.0f, GetControlRotation().Yaw, 0.0f).Vector();
	FVector Location = GetActorLocation() + Forward * 700.0f;
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(DevPhantom), false, this);
	if (GetWorld()->LineTraceSingleByChannel(Hit, GetActorLocation(), Location, ECC_Visibility, Params))
	{
		Location = Hit.Location - Forward * 80.0f;
	}
	Location.Z = GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (AHallucinationPhantom* Phantom = GetWorld()->SpawnActor<AHallucinationPhantom>(AHallucinationPhantom::StaticClass(), Location, FRotator::ZeroRotator, SpawnParams))
	{
		Phantom->InitPhantom(this, 0.8f);
	}
}

void AMarsCharacter::HandleStageChanged(EDiseaseStage OldStage, EDiseaseStage NewStage)
{
	if (NewStage > OldStage && AudioManager)
	{
		AudioManager->SpikeTinnitus(0.05f);
	}
}

void AMarsCharacter::HandleDeath(FName Cause)
{
	if (bIsDead)
	{
		return;
	}
	bIsDead = true;
	Holster();
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		DisableInput(PC);
	}
	if (AMarsGameMode* GameMode = GetWorld()->GetAuthGameMode<AMarsGameMode>())
	{
		GameMode->NotifyPlayerDied(Cause);
	}
}

void AMarsCharacter::OnCrouchToggle()
{
	if (bIsCrouched)
	{
		UnCrouch();
	}
	else
	{
		Crouch();
	}
}

// ----------------------------------------------------------------------------
// View feel: sensitivity, head-bob, weapon sway / breathing, recoil inertia
// ----------------------------------------------------------------------------

void AMarsCharacter::OnTurn(float Value)
{
	const FMarsUserSettings& S = FMarsUserSettings::Get();
	float V = Value * S.MouseSensitivity;
	if (S.bMouseSmoothing)
	{
		SmoothedLook.X = FMath::Lerp(SmoothedLook.X, V, 0.45f);
		V = SmoothedLook.X;
	}
	LookThisFrame.X = V;
	if (IsInspecting())
	{
		InspectActor->AddActorLocalRotation(FRotator(0.0f, -V * 4.0f, 0.0f));
		return;
	}
	AddControllerYawInput(V);
}

void AMarsCharacter::OnLookUp(float Value)
{
	const FMarsUserSettings& S = FMarsUserSettings::Get();
	float V = Value * S.MouseSensitivity * (S.bInvertY ? -1.0f : 1.0f);
	if (S.bMouseSmoothing)
	{
		SmoothedLook.Y = FMath::Lerp(SmoothedLook.Y, V, 0.45f);
		V = SmoothedLook.Y;
	}
	LookThisFrame.Y = V;
	if (IsInspecting())
	{
		InspectActor->AddActorLocalRotation(FRotator(0.0f, 0.0f, V * 4.0f));
		return;
	}
	AddControllerPitchInput(V);
}

void AMarsCharacter::AddRecoil(float PitchDegrees, float YawDegrees)
{
	AddControllerPitchInput(-PitchDegrees);
	AddControllerYawInput(YawDegrees);
	// Return ~55 % of the kick over the next few frames (muscle recovery), keep the rest (inertia).
	RecoilDebt += FVector2D(PitchDegrees, -YawDegrees) * 0.55f;
	ViewKick = FMath::Min(ViewKick + 1.0f, 1.6f);
}

void AMarsCharacter::UpdateViewFeel(float DeltaTime)
{
	const FMarsUserSettings& S = FMarsUserSettings::Get();

	// Recoil recovery.
	if (!RecoilDebt.IsNearlyZero(0.001f))
	{
		const FVector2D Step = RecoilDebt * FMath::Min(DeltaTime * 9.0f, 1.0f);
		RecoilDebt -= Step;
		AddControllerPitchInput(Step.X);
		AddControllerYawInput(Step.Y);
	}
	ViewKick = FMath::FInterpTo(ViewKick, 0.0f, DeltaTime, 12.0f);

	// Head-bob: low gravity = long, floaty strides, phase-locked to the footfalls so the head is at the bottom of
	// its arc exactly when a boot lands (half a sine per step; the sideways sway alternates with the feet).
	const float Speed2D = GetVelocity().Size2D();
	const bool bGrounded = !GetCharacterMovement()->IsFalling();
	const float MoveFrac = bGrounded ? FMath::Clamp(Speed2D / 400.0f, 0.0f, 1.3f) : 0.0f;
	BobBlend = FMath::FInterpTo(BobBlend, MoveFrac, DeltaTime, 6.0f);
	// The step counter wraps at 1024 = an even number of half-periods, so the bob never jumps.
	BobTime = PI * (static_cast<float>(StepCount & 1023) + FMath::Clamp(StepDistance / FMath::Max(StrideNow, 1.0f), 0.0f, 1.0f));
	BreathTime += DeltaTime * (0.9f + Biometrics->HeartRateBpm / 120.0f);
	// The suit is heavy: a deeper, slower bob than bare legs, and a little roll toward the planted foot.
	const float SuitWeight = (Suit && Suit->IsSuitDonned()) ? 1.25f : 1.0f;
	const float BobAmp = 2.2f * S.HeadBob * BobBlend * SuitWeight * (bIsCrouched ? 0.6f : 1.0f);
	const FVector Bob(0.0f, FMath::Sin(BobTime) * BobAmp * 0.6f, FMath::Abs(FMath::Sin(BobTime)) * BobAmp - BobAmp * 0.5f);
	const float BobRoll = FMath::Sin(BobTime) * 0.45f * S.HeadBob * BobBlend * SuitWeight;

	// Camera-only spring: footfall weight, landings and interaction nudges. Never touches the aim. Sub-stepped so
	// a hitch (shader compile, level stream) cannot blow it up.
	{
		const float Stiffness = 150.0f;
		const float Damping = 2.0f * FMath::Sqrt(Stiffness) * 0.72f;
		float Remaining = FMath::Min(DeltaTime, 0.1f);
		while (Remaining > KINDA_SMALL_NUMBER)
		{
			const float H = FMath::Min(Remaining, 1.0f / 120.0f);
			ImpulseDownVel += (-Stiffness * ImpulseDown - Damping * ImpulseDownVel) * H;
			ImpulseDown += ImpulseDownVel * H;
			ImpulseNodVel += (-Stiffness * ImpulseNod - Damping * ImpulseNodVel) * H;
			ImpulseNod += ImpulseNodVel * H;
			Remaining -= H;
		}
		ImpulseDown = FMath::Clamp(ImpulseDown, -4.0f, 16.0f);
		ImpulseNod = FMath::Clamp(ImpulseNod, -2.0f, 5.0f);
	}
	const float Motion = S.HeadBob > 0.0f ? FMath::Lerp(0.5f, 1.0f, S.HeadBob) : 0.0f;

	// Eye height follows crouching (maintenance ducts are 1.35 m high).
	// Resting on the bunk: the head sinks and tips over as the eyes close, and comes back up on waking (follows the
	// sleep fade, so it is never a cut).
	const float SleepFade = GetSleepFade();
	const float StandEye = bIsCrouched ? 30.0f : 68.0f;
	EyeHeight = FMath::FInterpTo(EyeHeight, FMath::Lerp(StandEye, 14.0f, SleepFade), DeltaTime, 10.0f);
	FirstPersonCamera->SetRelativeLocation(FVector(0.0f, Bob.Y, EyeHeight + Bob.Z - ImpulseDown * Motion));
	FirstPersonCamera->ClearAdditiveOffset();
	const float OffPitch = -ImpulseNod * Motion - SleepFade * 9.0f;
	const float OffRoll = BobRoll * (Motion > 0.0f ? 1.0f : 0.0f) + SleepFade * 16.0f;
	if (FMath::Abs(OffPitch) > 0.001f || FMath::Abs(OffRoll) > 0.001f)
	{
		FirstPersonCamera->AddAdditiveOffset(FTransform(FRotator(OffPitch, 0.0f, OffRoll)), 0.0f);
	}

	// Weapon sway: lags behind the look direction, breathes, bobs with the stride, kicks back on fire.
	if (EquippedItem)
	{
		const float Sway = S.WeaponSway;
		const FRotator TargetRot(
			FMath::Clamp(LookThisFrame.Y * 1.6f, -5.0f, 5.0f) * Sway + FMath::Sin(BreathTime * 2.0f) * 0.6f * Sway + ViewKick * 4.0f,
			FMath::Clamp(-LookThisFrame.X * 1.6f, -5.0f, 5.0f) * Sway,
			FMath::Clamp(-LookThisFrame.X * 1.2f, -4.0f, 4.0f) * Sway);
		SwayRotation = FMath::RInterpTo(SwayRotation, TargetRot, DeltaTime, 7.0f);
		const FVector TargetLoc(
			-ViewKick * 3.5f,
			FMath::Sin(BobTime) * 0.6f * BobBlend * Sway,
			-FMath::Abs(FMath::Sin(BobTime)) * 0.5f * BobBlend * Sway + FMath::Sin(BreathTime * 2.0f) * 0.25f * Sway);
		SwayLocation = FMath::VInterpTo(SwayLocation, TargetLoc, DeltaTime, 14.0f);
		// Sway is an offset ON TOP of the hold pose (overwriting it parked the gun inside the lens).
		EquippedItem->SetActorRelativeLocation(EquippedItem->HeldOffset + SwayLocation);
		EquippedItem->SetActorRelativeRotation((FQuat(EquippedItem->HeldRotation) * FQuat(SwayRotation)).Rotator());
	}
	LookThisFrame = FVector2D::ZeroVector;

	if (InspectActor)
	{
		InspectActor->SetActorRelativeLocation(FVector(42.0f, 0.0f, -2.0f + FMath::Sin(BreathTime * 2.0f) * 0.3f));
	}
}

void AMarsCharacter::OnToggleHUD()
{
	if (APlayerController* PC = Cast<APlayerController>(Controller))
	{
		if (AMarsHUD* Hud = Cast<AMarsHUD>(PC->GetHUD()))
		{
			Hud->ToggleMinimalHUD();
		}
	}
}

void AMarsCharacter::OnToggleMap()
{
	if (APlayerController* PC = Cast<APlayerController>(Controller))
	{
		if (AMarsHUD* Hud = Cast<AMarsHUD>(PC->GetHUD()))
		{
			Hud->ToggleMap();
		}
	}
}

void AMarsCharacter::OnPause()
{
	if (IsInspecting())
	{
		EndInspect();
		return;
	}
	if (AMarsGameMode* GM = GetWorld()->GetAuthGameMode<AMarsGameMode>())
	{
		GM->TogglePauseMenu();
	}
}

// ----------------------------------------------------------------------------
// Item inspection
// ----------------------------------------------------------------------------

void AMarsCharacter::BeginInspect(EMarsItemType ItemType, bool bForce)
{
	if (bIsDead || ItemType == EMarsItemType::None)
	{
		return;
	}
	InspectedTypes.Add(ItemType);
	if (!bForce && !FMarsUserSettings::Get().bInspectNewItems)
	{
		return;
	}
	EndInspect();

	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* A = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, P);
	if (!A)
	{
		return;
	}
	USceneComponent* Root = NewObject<USceneComponent>(A, TEXT("InspectRoot"));
	A->SetRootComponent(Root);
	Root->RegisterComponent();
	USceneComponent* Model = NewObject<USceneComponent>(A, TEXT("InspectModel"));
	Model->SetupAttachment(Root);
	Model->RegisterComponent();
	AMarsPropBuilder::BuildProp(Model, AMarsPropBuilder::GetPropForItem(ItemType), 1.0f, false, 0.35f);

	// Fit into ~16 cm and centre it on the pivot.
	A->AttachToComponent(FirstPersonCamera, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	const FBox Bounds = A->GetComponentsBoundingBox(true);
	if (Bounds.IsValid)
	{
		const float Extent = FMath::Max(Bounds.GetExtent().GetMax(), 1.0f);
		const float Scale = FMath::Clamp(8.0f / Extent, 0.15f, 3.0f);
		const FVector LocalCenter = Root->GetComponentTransform().InverseTransformPosition(Bounds.GetCenter());
		Model->SetRelativeScale3D(FVector(Scale));
		Model->SetRelativeLocation(-LocalCenter * Scale);
	}
	A->SetActorRelativeRotation(FRotator(0.0f, 150.0f, 0.0f));
	for (UActorComponent* C : A->GetComponents())
	{
		if (UPrimitiveComponent* Prim = Cast<UPrimitiveComponent>(C))
		{
			Prim->SetCastShadow(false);
		}
	}
	InspectActor = A;
	InspectItem = ItemType;
	if (EquippedItem)
	{
		EquippedItem->SetActorHiddenInGame(true);
	}
}

void AMarsCharacter::EndInspect()
{
	if (InspectActor)
	{
		InspectActor->Destroy();
		InspectActor = nullptr;
		if (AudioManager)
		{
			AudioManager->PlayUIBeep(1.1f);
		}
		if (EquippedItem)
		{
			EquippedItem->SetActorHiddenInGame(false);
		}
	}
	InspectItem = EMarsItemType::None;
}

void AMarsCharacter::OnWristDisplay()
{
	if (SuitViewmodel && Suit && Suit->IsSuitDonned())
	{
		SuitViewmodel->ToggleRaised();
		if (AudioManager)
		{
			AudioManager->PlayUIBeep(SuitViewmodel->IsRaised() ? 1.4f : 1.0f);
		}
	}
}

// ----------------------------------------------------------------------------
// Sleep: fade out (1.5 s) -> skip to morning -> fade in (2.5 s)
// ----------------------------------------------------------------------------

void AMarsCharacter::BeginSleep()
{
	BeginRest(7.0f, true);
}

void AMarsCharacter::BeginRest(float TargetHour, bool bSleep)
{
	if (IsSleeping() || bIsDead)
	{
		return;
	}
	RestTargetHour = TargetHour;
	bRestIsSleep = bSleep;
	SleepTime = 0.0f;
	bSleepApplied = false;
	Holster();
	if (APlayerController* PC = Cast<APlayerController>(Controller))
	{
		PC->SetIgnoreMoveInput(true);
		PC->SetIgnoreLookInput(true);
	}
}

float AMarsCharacter::GetSleepFade() const
{
	if (!IsSleeping())
	{
		return 0.0f;
	}
	if (SleepTime < 1.5f)
	{
		return SleepTime / 1.5f;
	}
	if (SleepTime < 3.5f)
	{
		return 1.0f;
	}
	return FMath::Clamp(1.0f - (SleepTime - 3.5f) / 2.5f, 0.0f, 1.0f);
}

void AMarsCharacter::UpdateSleep(float DeltaTime)
{
	if (!IsSleeping())
	{
		return;
	}
	SleepTime += DeltaTime;
	if (!bSleepApplied && SleepTime >= 1.6f)
	{
		bSleepApplied = true;
		if (Fatigue)
		{
			const float Hours = bRestIsSleep && FMath::IsNearlyEqual(RestTargetHour, 7.0f) ? Fatigue->GetHoursUntilMorning() : Fatigue->GetHoursUntil(RestTargetHour);
			Fatigue->PerformRest(Hours, bRestIsSleep);
		}
		if (AMarsGameMode* GM = GetWorld()->GetAuthGameMode<AMarsGameMode>())
		{
			GM->RequestCheckpoint(bRestIsSleep ? TEXT("NEW SOL") : TEXT("REST"));
		}
	}
	if (SleepTime >= 6.0f)
	{
		SleepTime = -1.0f;
		if (APlayerController* PC = Cast<APlayerController>(Controller))
		{
			// Reset rather than decrement: the lock is a counter, and a double rest must never leave you frozen.
			PC->ResetIgnoreMoveInput();
			PC->ResetIgnoreLookInput();
		}
	}
}

void AMarsCharacter::OnToggleWaypoints()
{
	if (UMarsNarrativeDirector* Story = UMarsNarrativeDirector::Get(this))
	{
		Story->ToggleWaypoints();
		ShowNotification(FText::FromString(Story->AreWaypointsEnabled() ? TEXT("NAV WAYPOINTS ON") : TEXT("NAV WAYPOINTS OFF")), 1.5f);
	}
}

bool AMarsCharacter::IsLampOn() const
{
	return HelmetLamp && HelmetLamp->IsVisible();
}

void AMarsCharacter::OnToggleLamp()
{
	if (HelmetLamp)
	{
		HelmetLamp->SetVisibility(!HelmetLamp->IsVisible());
		if (AudioManager)
		{
			AudioManager->PlayUIBeep(HelmetLamp->IsVisible() ? 1.5f : 1.0f);
		}
	}
}

// ----------------------------------------------------------------------------
// Inventory screen actions
// ----------------------------------------------------------------------------

namespace
{
	bool IsConsumableItem(EMarsItemType T)
	{
		switch (T)
		{
		case EMarsItemType::O2Canister:
		case EMarsItemType::MethyleneBlueCartridge:
		case EMarsItemType::IodinePills:
		case EMarsItemType::NeuroAntitoxin:
		case EMarsItemType::Amifostine:
		case EMarsItemType::WaterPouch:
		case EMarsItemType::FoodRation:
		case EMarsItemType::ChlorellaPaste:
		case EMarsItemType::AntiParasiticSerum:
			return true;
		default:
			return false;
		}
	}
}

FString AMarsCharacter::GetInventoryUseLabel(EMarsItemType ItemType) const
{
	switch (ItemType)
	{
	case EMarsItemType::O2Canister:             return Suit && Suit->IsSuitDonned() ? TEXT("REFILL SUIT O2") : TEXT("BREATHE FROM O2 MASK");
	case EMarsItemType::WaterPouch:             return TEXT("DRINK");
	case EMarsItemType::FoodRation:
	case EMarsItemType::ChlorellaPaste:         return TEXT("EAT");
	case EMarsItemType::MethyleneBlueCartridge:
	case EMarsItemType::NeuroAntitoxin:
	case EMarsItemType::AntiParasiticSerum:     return TEXT("INJECT");
	case EMarsItemType::Amifostine:             return TEXT("USE AUTO-INJECTOR");
	case EMarsItemType::IodinePills:            return TEXT("TAKE PILLS");
	default:                                    return TEXT("TAKE IN HAND / EXAMINE");
	}
}

EMarsInventoryUse AMarsCharacter::UseInventoryItem(EMarsItemType ItemType)
{
	if (bIsDead || !Inventory || !Inventory->HasItem(ItemType))
	{
		return EMarsInventoryUse::Failed;
	}
	if (UMarsItemLibrary::IsEquippable(ItemType))
	{
		EndInspect();
		EquipItem(ItemType);
		return EMarsInventoryUse::Equipped;
	}
	if (IsConsumableItem(ItemType))
	{
		if (ItemType == EMarsItemType::MethyleneBlueCartridge || ItemType == EMarsItemType::IodinePills
			|| ItemType == EMarsItemType::NeuroAntitoxin || ItemType == EMarsItemType::Amifostine || ItemType == EMarsItemType::AntiParasiticSerum)
		{
			SelectedMedication = ItemType;
		}
		return UseConsumable(ItemType) ? EMarsInventoryUse::Consumed : EMarsInventoryUse::Failed;
	}
	// Parts, samples, transistors, cultures, beacons: hold it up and turn it over in your hands.
	Holster();
	BeginInspect(ItemType, true);
	return IsInspecting() ? EMarsInventoryUse::Held : EMarsInventoryUse::Failed;
}

bool AMarsCharacter::DropInventoryItem(EMarsItemType ItemType)
{
	if (bIsDead || !Inventory || !Inventory->HasItem(ItemType))
	{
		return false;
	}
	FVector Where = GetActorLocation() + GetActorForwardVector() * 90.0f;
	FHitResult Floor;
	if (GetWorld()->LineTraceSingleByChannel(Floor, Where, Where - FVector(0, 0, 400.0f), ECC_Visibility, FCollisionQueryParams(SCENE_QUERY_STAT(DropItem), false, this)))
	{
		Where = Floor.ImpactPoint + FVector(0, 0, 15.0f);
	}
	const FTransform Xf(FRotator(0.0f, GetActorRotation().Yaw, 0.0f), Where);
	AMarsPickup* Pickup = GetWorld()->SpawnActorDeferred<AMarsPickup>(AMarsPickup::StaticClass(), Xf, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Pickup)
	{
		return false;
	}
	Pickup->ItemType = ItemType;
	Pickup->Count = 1;
	Pickup->FinishSpawning(Xf);
	Inventory->RemoveItem(ItemType, 1);
	if (EquippedItem && !Inventory->HasItem(ItemType) && UMarsItemLibrary::IsEquippable(ItemType))
	{
		Holster();
	}
	return true;
}

void AMarsCharacter::AssignBeltSlot(int32 Index, EMarsItemType ItemType)
{
	if (!BeltSlots.IsValidIndex(Index))
	{
		return;
	}
	FString Short = UMarsItemLibrary::GetItemName(ItemType).ToString().ToUpper();
	Short.ReplaceInline(TEXT(" "), TEXT(""));
	BeltSlots[Index].ItemType = ItemType;
	BeltSlots[Index].ShortName = Short.Left(5);
	BeltSlots[Index].bShowCount = !UMarsItemLibrary::IsEquippable(ItemType);
}

void AMarsCharacter::OnInventory()
{
	if (HandsFull())
	{
		return;
	}
	if (AMarsGameMode* GM = GetWorld()->GetAuthGameMode<AMarsGameMode>())
	{
		GM->ToggleInventory();
	}
}

// ----------------------------------------------------------------------------
// Two-handed carry
// ----------------------------------------------------------------------------

bool AMarsCharacter::HandsFull()
{
	if (!IsCarrying())
	{
		return false;
	}
	ShowNotification(FText::FromString(FString::Printf(TEXT("HANDS FULL - YOU ARE CARRYING THE %s. X TO SET IT DOWN"),
		*(AMarsCargoCrate::SampleName(CarriedItem).ToUpper() + (bCarriedCrated ? TEXT(" CRATE") : TEXT(""))))), 2.0f);
	return true;
}

void AMarsCharacter::OnHolsterKey()
{
	if (IsCarrying())
	{
		SetDownCarried();
		return;
	}
	Holster();
}

bool AMarsCharacter::BeginCarry(EMarsItemType Item, bool bCrated)
{
	if (bIsDead || IsCarrying() || Item == EMarsItemType::None)
	{
		return false;
	}
	if (IsInspecting())
	{
		EndInspect();
	}
	Holster();
	CarriedItem = Item;
	bCarriedCrated = bCrated;
	CarryBobTime = 0.0f;
	RebuildCarryModel();
	if (AudioManager)
	{
		AudioManager->PlayRatchet();
	}
	return true;
}

void AMarsCharacter::EndCarry()
{
	CarriedItem = EMarsItemType::None;
	bCarriedCrated = false;
	if (CarryModel)
	{
		CarryModel->Destroy();
		CarryModel = nullptr;
	}
}

void AMarsCharacter::SetCarriedCrated(bool bCrated)
{
	if (!IsCarrying())
	{
		return;
	}
	bCarriedCrated = bCrated;
	RebuildCarryModel();
}

void AMarsCharacter::SetDownCarried()
{
	if (!IsCarrying())
	{
		return;
	}
	const FRotator Facing(0.0f, GetActorRotation().Yaw, 0.0f);
	FVector Where = GetActorLocation() + Facing.Vector() * 75.0f;
	FHitResult Floor;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SetDownTrace), false, this);
	if (GetWorld()->LineTraceSingleByChannel(Floor, Where, Where - FVector(0, 0, 400.0f), ECC_Visibility, Params))
	{
		Where = Floor.ImpactPoint;
	}
	// The crate's root box is centred 20 cm above its base.
	AMarsCargoCrate::SpawnCrate(GetWorld(), FTransform(FRotator(0.0f, Facing.Yaw + 90.0f, 0.0f), Where + FVector(0, 0, 20.0f)), CarriedItem, bCarriedCrated, false);
	EndCarry();
	if (AudioManager)
	{
		AudioManager->PlayFootstep(1.4f, GetFootSurface());
	}
	ShowNotification(FText::FromString(TEXT("SET DOWN - E TO PICK IT UP AGAIN")), 2.0f);
}

void AMarsCharacter::RebuildCarryModel()
{
	if (CarryModel)
	{
		CarryModel->Destroy();
		CarryModel = nullptr;
	}
	if (!IsCarrying() || !FirstPersonCamera)
	{
		return;
	}
	if (AMarsCargoCrate* Held = AMarsCargoCrate::SpawnCrate(GetWorld(), FirstPersonCamera->GetComponentTransform(), CarriedItem, bCarriedCrated, true))
	{
		Held->AttachToComponent(FirstPersonCamera, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		// Long axis across your view, gloves at both ends; forearms come back toward the camera.
		Held->SetActorRelativeLocation(CarryHoldOffset());
		Held->SetActorRelativeRotation(FRotator(0.0f, 90.0f, 0.0f));
		CarryModel = Held;
	}
}

FVector AMarsCharacter::CarryHoldOffset() const
{
	// A crate is tall enough to show from chest height; a shallow open sample tray is held higher and closer,
	// or it would sit below the bottom of the screen.
	// (The crate actor's model sits 20 cm below its origin, so the tray ends up about 22 degrees below centre.)
	return bCarriedCrated ? FVector(62.0f, 0.0f, -38.0f) : FVector(72.0f, 0.0f, -6.0f);
}

void AMarsCharacter::UpdateCarryModel(float DeltaTime)
{
	if (!CarryModel)
	{
		return;
	}
	const float Speed01 = FMath::Clamp(GetVelocity().Size2D() / 300.0f, 0.0f, 1.0f);
	CarryBobTime += DeltaTime * (1.0f + 7.0f * Speed01);
	const float Bob = FMath::Sin(CarryBobTime) * Speed01;
	CarryModel->SetActorRelativeLocation(CarryHoldOffset() + FVector(0.0f, Bob * 1.2f, -FMath::Abs(Bob) * 2.2f));
	CarryModel->SetActorRelativeRotation(FRotator(0.0f, 90.0f, Bob * 2.0f));
}

void AMarsCharacter::MarsWalk(float Seconds)
{
	DevWalkTime = FMath::Max(Seconds, 0.1f);
	UE_LOG(LogMarsSurvival, Log, TEXT("MarsWalk from %s in %s"), *GetActorLocation().ToCompactString(), CurrentModule.IsValid() ? *CurrentModule->GetModuleName() : TEXT("(outside)"));
	if (const UMarsStationSubsystem* Station = GetWorld()->GetSubsystem<UMarsStationSubsystem>())
	{
		for (AMarsBaseModule* M : Station->GetModules())
		{
			if (M && M->IsPointInside(FirstPersonCamera->GetComponentLocation(), 0.0f))
			{
				UE_LOG(LogMarsSurvival, Log, TEXT("MarsWalk: eye inside %s"), *M->GetModuleName());
			}
		}
	}
}

void AMarsCharacter::MarsRoute(const FString& Module, const FString& Points)
{
	DevRoute.Reset();
	DevRouteCrouch.Reset();
	DevRouteNeedZ.Reset();
	DevRouteUse.Reset();
	DevRouteWait = 0.0f;
	DevRouteIdx = INDEX_NONE;
	if (const AMarsBaseModule* M = FindModuleByName(Module))
	{
		DevRouteXf = M->GetActorTransform();
	}
	TArray<FString> Legs;
	Points.ParseIntoArray(Legs, TEXT("/"));
	for (FString Leg : Legs)
	{
		// Suffixes: 'e' = press E on arrival (facing the next waypoint), 'c' = crouch for this leg.
		const bool bUse = Leg.EndsWith(TEXT("e"));
		Leg.RemoveFromEnd(TEXT("e"));
		const bool bCrouch = Leg.EndsWith(TEXT("c"));
		Leg.RemoveFromEnd(TEXT("c"));
		TArray<FString> V;
		Leg.ParseIntoArray(V, TEXT(","));
		if (V.Num() < 2)
		{
			continue;
		}
		DevRoute.Add(FVector(FCString::Atof(*V[0]), FCString::Atof(*V[1]), V.Num() > 2 ? FCString::Atof(*V[2]) : 0.0f));
		DevRouteNeedZ.Add(V.Num() > 2);
		DevRouteCrouch.Add(bCrouch);
		DevRouteUse.Add(bUse);
	}
	if (DevRoute.Num() > 0)
	{
		DevRouteIdx = 0;
		DevRouteStall = 0.0f;
		DevRouteBest = TNumericLimits<float>::Max();
		UE_LOG(LogMarsSurvival, Log, TEXT("MarsRoute: %d waypoints in %s from %s"), DevRoute.Num(), *Module, *DevRouteXf.InverseTransformPosition(GetActorLocation()).ToCompactString());
	}
}

void AMarsCharacter::MarsAuditDoors()
{
	const UMarsStationSubsystem* Station = GetWorld()->GetSubsystem<UMarsStationSubsystem>();
	if (!Station)
	{
		return;
	}
	int32 Doors = 0, Problems = 0;
	for (AMarsBaseModule* M : Station->GetModules())
	{
		if (!M)
		{
			continue;
		}
		const float HL = M->RoomSize.X * 0.5f, HW = M->RoomSize.Y * 0.5f, T = M->WallThickness;
		struct FDoorSpec { const TCHAR* Name; FVector Pos; FVector Normal; FVector2D Size; };
		TArray<FDoorSpec> Specs;
		const FVector2D Front = M->FrontDoorwaySize.X > 1.0f ? M->FrontDoorwaySize : M->DoorwaySize;
		const FVector2D Right = M->RightDoorwaySize.X > 1.0f ? M->RightDoorwaySize : M->SideDoorwaySize;
		if (M->bFrontDoorway) { Specs.Add({ TEXT("front"), FVector(HL + T * 0.5f, 0, 0), FVector(1, 0, 0), Front }); }
		if (M->bBackDoorway) { Specs.Add({ TEXT("back"), FVector(-HL - T * 0.5f, 0, 0), FVector(-1, 0, 0), M->DoorwaySize }); }
		if (M->bLeftDoorway) { Specs.Add({ TEXT("left"), FVector(M->LeftDoorwayOffset, -HW - T * 0.5f, 0), FVector(0, -1, 0), M->SideDoorwaySize }); }
		if (M->bRightDoorway) { Specs.Add({ TEXT("right"), FVector(M->RightDoorwayOffset, HW + T * 0.5f, 0), FVector(0, 1, 0), Right }); }
		for (const FDoorSpec& D : Specs)
		{
			++Doors;
			// Walk-through zone: the opening's width (minus the jambs), 110 cm into the room on each side, ankle to head.
			const float Top = FMath::Min(D.Size.Y - 8.0f, 175.0f);
			const FVector Along = FVector::CrossProduct(FVector::UpVector, D.Normal);
			const FVector Ext(T * 0.5f + 110.0f, D.Size.X * 0.5f - 10.0f, (Top - 14.0f) * 0.5f);
			const FQuat Rot = M->GetActorQuat() * FRotationMatrix::MakeFromXY(D.Normal, Along).ToQuat();
			const FVector Center = M->GetActorTransform().TransformPosition(D.Pos + FVector(0, 0, 14.0f + Ext.Z));
			TArray<FOverlapResult> Hits;
			FCollisionQueryParams Params(TEXT("MarsAuditDoors"), false, this);
			GetWorld()->OverlapMultiByChannel(Hits, Center, Rot, ECC_Pawn, FCollisionShape::MakeBox(Ext), Params);
			for (const FOverlapResult& H : Hits)
			{
				const UPrimitiveComponent* C = H.GetComponent();
				const AActor* A = H.GetActor();
				if (!C || !A || !H.bBlockingHit || C->GetCollisionResponseToChannel(ECC_Pawn) != ECR_Block
					|| A->IsA<AMarsBaseModule>() || A->IsA<AMarsBulkheadDoor>() || A->IsA<AMarsVentHatch>() || A->IsA<APawn>())
				{
					continue;
				}
				++Problems;
				FString What = A->GetName();
				if (const AMarsPropBuilder* Prop = Cast<AMarsPropBuilder>(A))
				{
					What += TEXT(" ") + StaticEnum<EMarsPropKind>()->GetNameStringByValue(static_cast<int64>(Prop->Kind));
				}
				UE_LOG(LogMarsSurvival, Warning, TEXT("MarsAuditDoors: %s %s doorway blocked by %s (%s) at %s, actor at %s"), *M->GetModuleName(), D.Name,
					*What, *C->GetName(), *M->GetActorTransform().InverseTransformPosition(C->Bounds.Origin).ToCompactString(),
					*M->GetActorTransform().InverseTransformPosition(A->GetActorLocation()).ToCompactString());
			}
		}
	}
	UE_LOG(LogMarsSurvival, Log, TEXT("MarsAuditDoors: %d doorways checked, %d blockers"), Doors, Problems);

	// Floor / ceiling openings (stair well, ladder chute): nothing visible may sit in the hole - collision or not -
	// except the ladder, the staircase and the well rail. (Rooftop gear and floor runners used to.)
	int32 Holes = 0, Intruders = 0;
	for (AMarsBaseModule* M : Station->GetModules())
	{
		if (!M || (!M->bFloorOpening && !M->bCeilingOpening))
		{
			continue;
		}
		const float T = M->WallThickness, H = M->RoomSize.Z;
		TArray<FBox> LocalHoles;
		auto AddHole = [&LocalHoles](const FVector4& R, float Z0, float Z1)
		{
			LocalHoles.Add(FBox(FVector(R.X - R.Z * 0.5f + 4.0f, R.Y - R.W * 0.5f + 4.0f, Z0), FVector(R.X + R.Z * 0.5f - 4.0f, R.Y + R.W * 0.5f - 4.0f, Z1)));
		};
		if (M->bFloorOpening) { AddHole(M->FloorOpeningRect, -T - 30.0f, 30.0f); }
		if (M->bCeilingOpening) { AddHole(M->CeilingOpeningRect, H - 30.0f, H + T + 30.0f); }
		Holes += LocalHoles.Num();
		const FTransform Xf = M->GetActorTransform();
		for (TObjectIterator<UPrimitiveComponent> It; It; ++It)
		{
			UPrimitiveComponent* C = *It;
			const AActor* A = C ? C->GetOwner() : nullptr;
			if (!A || !C->IsRegistered() || !IsValid(C) || C->GetWorld() != GetWorld() || !C->IsVisible() || A == M || A->IsA<APawn>() || A->IsA<AMarsLadder>() || A->IsHidden())
			{
				continue;
			}
			if (const AMarsPropBuilder* Prop = Cast<AMarsPropBuilder>(A))
			{
				if (Prop->Kind == EMarsPropKind::Staircase || Prop->Kind == EMarsPropKind::WellRailing)
				{
					continue;
				}
			}
			if (A->GetAttachParentActor() == this || A == EquippedItem || A == CarryModel)
			{
				continue;
			}
			// Component bounds in the module's frame (yaw-only modules: corners are enough).
			const FBox WorldBox = C->Bounds.GetBox();
			FBox Local(ForceInit);
			for (int32 k = 0; k < 8; ++k)
			{
				const FVector Corner((k & 1) ? WorldBox.Max.X : WorldBox.Min.X, (k & 2) ? WorldBox.Max.Y : WorldBox.Min.Y, (k & 4) ? WorldBox.Max.Z : WorldBox.Min.Z);
				Local += Xf.InverseTransformPosition(Corner);
			}
			for (const FBox& Hole : LocalHoles)
			{
				if (Hole.Intersect(Local) && Local.GetSize().GetMax() < 3000.0f)
				{
					++Intruders;
					FString What = A->GetName();
					if (const AMarsPropBuilder* Prop = Cast<AMarsPropBuilder>(A))
					{
						What += TEXT(" ") + StaticEnum<EMarsPropKind>()->GetNameStringByValue(static_cast<int64>(Prop->Kind));
					}
					UE_LOG(LogMarsSurvival, Warning, TEXT("MarsAuditDoors: opening in %s intruded by %s (%s) local box %s - %s"), *M->GetModuleName(), *What, *C->GetName(),
						*Local.Min.ToCompactString(), *Local.Max.ToCompactString());
					break;
				}
			}
		}
	}
	UE_LOG(LogMarsSurvival, Log, TEXT("MarsAuditDoors: %d floor/ceiling openings checked, %d intruders"), Holes, Intruders);
}

void AMarsCharacter::MarsPick(float ScreenX, float ScreenY)
{
	APlayerController* PC = Cast<APlayerController>(GetController());
	FVector Origin, Dir;
	if (!PC || !PC->DeprojectScreenPositionToWorld(ScreenX, ScreenY, Origin, Dir))
	{
		UE_LOG(LogMarsSurvival, Warning, TEXT("MarsPick: cannot deproject (%.0f, %.0f)"), ScreenX, ScreenY);
		return;
	}
	const FVector End = Origin + Dir * 800.0f;
	TArray<TPair<float, FString>> Hits;
	for (TObjectIterator<UPrimitiveComponent> It; It; ++It)
	{
		UPrimitiveComponent* P = *It;
		if (!P || P->GetWorld() != GetWorld() || !P->IsRegistered() || !P->IsVisible() || P->GetOwner() == this || !P->GetOwner())
		{
			continue;
		}
		FVector HitPoint, HitNormal;
		float Time = 0.0f;
		const FBox Box = P->Bounds.GetBox();
		if (Box.IsInside(Origin))
		{
			continue; // the room shell around the camera: on every ray, says nothing
		}
		if (!FMath::LineExtentBoxIntersection(Box, Origin, End, FVector::ZeroVector, HitPoint, HitNormal, Time))
		{
			continue;
		}
		const UStaticMeshComponent* SM = Cast<UStaticMeshComponent>(P);
		Hits.Add({ Time * 800.0f, FString::Printf(TEXT("%s . %s [%s] bounds %s"), *P->GetOwner()->GetName(), *P->GetName(),
			SM && SM->GetStaticMesh() ? *SM->GetStaticMesh()->GetName() : *P->GetClass()->GetName(), *Box.GetExtent().ToCompactString()) });
	}
	Hits.Sort([](const TPair<float, FString>& A, const TPair<float, FString>& B) { return A.Key < B.Key; });
	UE_LOG(LogMarsSurvival, Log, TEXT("MarsPick (%.0f, %.0f): %d components on the ray"), ScreenX, ScreenY, Hits.Num());
	for (int32 i = 0; i < FMath::Min(Hits.Num(), 14); ++i)
	{
		UE_LOG(LogMarsSurvival, Log, TEXT("MarsPick   %4.0f cm  %s"), Hits[i].Key, *Hits[i].Value);
	}
}

void AMarsCharacter::MarsAuditProps()
{
	// Builds every prop kind on a scratch actor (never registered or rendered) and looks for parts that touch
	// nothing: a piece floating off its model. Parts are joined when their boxes (1 cm grown) meet; pieces resting
	// on the prop's floor plane count as joined through the floor.
	AActor* Host = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform(FVector(0.0f, 0.0f, -500000.0f)));
	if (!Host)
	{
		return;
	}
	USceneComponent* Root = NewObject<USceneComponent>(Host, TEXT("AuditRoot"));
	Host->SetRootComponent(Root);
	const UEnum* KindEnum = StaticEnum<EMarsPropKind>();
	int32 Flagged = 0, Checked = 0;
	for (int32 E = 0; E < KindEnum->NumEnums() - 1; ++E)
	{
		const EMarsPropKind Kind = static_cast<EMarsPropKind>(KindEnum->GetValueByIndex(E));
		if (Kind == EMarsPropKind::None)
		{
			continue;
		}
		AMarsPropBuilder::BuildTint = FLinearColor(1.0f, 0.62f, 0.1f);
		AMarsPropBuilder::BuildExtent = FVector(400.0f, 100.0f, 250.0f);
		const TArray<UStaticMeshComponent*> Parts = AMarsPropBuilder::BuildProp(Root, Kind, 1.0f, false, 0.001f);   // self-lit: no bolt pass
		TArray<FBox> Boxes;
		for (UStaticMeshComponent* Part : Parts)
		{
			FTransform Xf = Part->GetRelativeTransform();
			for (const USceneComponent* Up = Part->GetAttachParent(); Up && Up != Root; Up = Up->GetAttachParent())
			{
				Xf = Xf * Up->GetRelativeTransform();
			}
			Boxes.Add(Part->GetStaticMesh() ? Part->GetStaticMesh()->GetBoundingBox().TransformBy(Xf) : FBox(Xf.GetLocation(), Xf.GetLocation()));
		}
		if (Boxes.Num() > 1)
		{
			++Checked;
			float FloorZ = TNumericLimits<float>::Max();
			for (const FBox& B : Boxes) { FloorZ = FMath::Min(FloorZ, static_cast<float>(B.Min.Z)); }
			// Union-find; index Boxes.Num() is the floor.
			TArray<int32> Up;
			for (int32 i = 0; i <= Boxes.Num(); ++i) { Up.Add(i); }
			auto Find = [&Up](int32 i) { while (Up[i] != i) { Up[i] = Up[Up[i]]; i = Up[i]; } return i; };
			for (int32 i = 0; i < Boxes.Num(); ++i)
			{
				if (Boxes[i].Min.Z <= FloorZ + 1.5f || FMath::Abs(Boxes[i].Min.Z) <= 1.5f)   // the lowest part, or the prop's ground plane
				{
					Up[Find(i)] = Find(Boxes.Num());
				}
				for (int32 j = i + 1; j < Boxes.Num(); ++j)
				{
					if (Boxes[i].ExpandBy(1.0f).Intersect(Boxes[j]))
					{
						Up[Find(i)] = Find(j);
					}
				}
			}
			TMap<int32, TArray<int32>> Islands;
			for (int32 i = 0; i < Boxes.Num(); ++i) { Islands.FindOrAdd(Find(i)).Add(i); }
			if (Islands.Num() > 1)
			{
				int32 MainKey = INDEX_NONE, MainN = -1;
				for (const TPair<int32, TArray<int32>>& Is : Islands) { if (Is.Value.Num() > MainN) { MainN = Is.Value.Num(); MainKey = Is.Key; } }
				FString Report;
				for (const TPair<int32, TArray<int32>>& Is : Islands)
				{
					if (Is.Key == MainKey) { continue; }
					FBox IsBox(ForceInit);
					for (const int32 i : Is.Value) { IsBox += Boxes[i]; }
					Report += FString::Printf(TEXT(" [%d part(s) #%d.. at %s size %s]"), Is.Value.Num(), Is.Value[0], *IsBox.GetCenter().ToCompactString(), *IsBox.GetSize().ToCompactString());
				}
				++Flagged;
				UE_LOG(LogMarsSurvival, Warning, TEXT("MarsAuditProps: %s - %d parts, %d loose island(s):%s"), *KindEnum->GetNameStringByIndex(E), Parts.Num(), Islands.Num() - 1, *Report);
			}
		}
		// Throw the parts (and any pivots) away before the next kind.
		TArray<USceneComponent*> Built;
		Root->GetChildrenComponents(true, Built);
		for (USceneComponent* Child : Built)
		{
			Child->DestroyComponent();
		}
	}
	Host->Destroy();
	UE_LOG(LogMarsSurvival, Log, TEXT("MarsAuditProps: %d prop kinds checked, %d with loose parts"), Checked, Flagged);
}

void AMarsCharacter::UpdateDevRoute(float DeltaTime)
{
	if (!DevRoute.IsValidIndex(DevRouteIdx) || bIsDead)
	{
		return;
	}
	if (DevRouteWait > 0.0f)
	{
		DevRouteWait -= DeltaTime;   // e.g. a hatch opening after an 'e' stop
		if (DevRouteWait <= 0.0f && bDevRoutePendingUse)
		{
			// The camera has turned by now (it follows the control rotation a frame later): press E.
			bDevRoutePendingUse = false;
			UpdateInteractionFocus();
			if (!FocusedActor.IsValid() && !bDevRouteAimRetried && Controller)
			{
				// Nothing under the crosshair: look around (up/down, a little left/right) until something usable is,
				// as a player would.
				bDevRouteAimRetried = true;
				const FVector Eye = FirstPersonCamera->GetComponentLocation();
				FCollisionQueryParams AimParams(TEXT("MarsRouteAim"), false, this);
				FString Seen;
				for (const float DYaw : { 0.0f, -10.0f, 10.0f, -20.0f, 20.0f, -30.0f, 30.0f })
				{
					for (float P = 15.0f; P >= -75.0f; P -= 5.0f)
					{
						const FRotator Look(P, DevRouteUseYaw + DYaw, 0.0f);
						FHitResult AimHit;
						const bool bHit = GetWorld()->LineTraceSingleByChannel(AimHit, Eye, Eye + Look.Vector() * InteractionRangeCm, ECC_Visibility, AimParams);
						if (DYaw == 0.0f && FMath::IsNearlyZero(FMath::Fmod(P, 15.0f)))
						{
							Seen += FString::Printf(TEXT(" %.0f:%s.%s@%.0f"), P, bHit && AimHit.GetActor() ? *AimHit.GetActor()->GetName() : TEXT("-"),
								bHit && AimHit.GetComponent() ? *AimHit.GetComponent()->GetName() : TEXT("-"), bHit ? AimHit.Distance : 0.0f);
						}
						if (bHit && AimHit.GetActor() && AimHit.GetActor()->GetClass()->ImplementsInterface(UMarsInteractable::StaticClass()))
						{
							Controller->SetControlRotation(Look);
							bDevRoutePendingUse = true;
							DevRouteWait = 0.35f;
							UE_LOG(LogMarsSurvival, Log, TEXT("MarsRoute: re-aiming at %s (yaw %+.0f, pitch %.0f)"), *AimHit.GetActor()->GetName(), DYaw, P);
							return;
						}
					}
				}
				UE_LOG(LogMarsSurvival, Warning, TEXT("MarsRoute: nothing usable from eye %s:%s"), *DevRouteXf.InverseTransformPosition(Eye).ToCompactString(), *Seen);
			}
			bDevRouteAimRetried = false;
			UE_LOG(LogMarsSurvival, Log, TEXT("MarsRoute: pressing E on %s"), FocusedActor.IsValid() ? *FocusedActor->GetName() : TEXT("(nothing)"));
			MarsUse(0.05f);
			DevRouteWait = 2.5f;
		}
		return;
	}
	const float HalfH = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FVector Local = DevRouteXf.InverseTransformPosition(GetActorLocation() - FVector(0.0f, 0.0f, HalfH));   // feet
	const FVector Goal = DevRoute[DevRouteIdx];
	const float D2 = FVector::Dist2D(Local, Goal);
	const float Dz = DevRouteNeedZ[DevRouteIdx] ? FMath::Abs(Local.Z - Goal.Z) : 0.0f;
	if (D2 < 35.0f && Dz < 40.0f)
	{
		UE_LOG(LogMarsSurvival, Log, TEXT("MarsRoute: waypoint %d reached at local %s (%s)"), DevRouteIdx, *Local.ToCompactString(),
			CurrentModule.IsValid() ? *CurrentModule->GetModuleName() : TEXT("outside"));
		if (DevRouteUse[DevRouteIdx] && DevRoute.IsValidIndex(DevRouteIdx + 1) && Controller)
		{
			// Face the next leg and look at the nearest thing you can use in that direction (like a player would), then E.
			// (Re-aimed before pressing if nothing usable is in view.)
			const FVector To = DevRouteXf.TransformPosition(DevRoute[DevRouteIdx + 1]) - GetActorLocation();
			DevRouteUseYaw = To.Rotation().Yaw;
			Controller->SetControlRotation(FRotator(-35.0f, DevRouteUseYaw, 0.0f));
			bDevRoutePendingUse = true;
			DevRouteWait = 0.35f;
		}
		++DevRouteIdx;
		DevRouteStall = 0.0f;
		DevRouteBest = TNumericLimits<float>::Max();
		if (!DevRoute.IsValidIndex(DevRouteIdx))
		{
			UE_LOG(LogMarsSurvival, Log, TEXT("MarsRoute DONE"));
			if (bIsCrouched) { UnCrouch(); }
		}
		return;
	}
	// Progress = getting closer in plan or in height (a ladder climb makes no 2D progress).
	const float Score = D2 + Dz;
	if (Score < DevRouteBest - 5.0f)
	{
		DevRouteBest = Score;
		DevRouteStall = 0.0f;
	}
	else if ((DevRouteStall += DeltaTime) > 4.0f)
	{
		UE_LOG(LogMarsSurvival, Warning, TEXT("MarsRoute STUCK before waypoint %d %s: feet at local %s (%s), mode %d, ladder %s"), DevRouteIdx, *Goal.ToCompactString(), *Local.ToCompactString(),
			CurrentModule.IsValid() ? *CurrentModule->GetModuleName() : TEXT("outside"), static_cast<int32>(GetCharacterMovement()->MovementMode), ActiveLadder.IsValid() ? TEXT("yes") : TEXT("no"));
		// What is the capsule touching? (A slightly fat capsule: anything blocking pawns within 4 cm.)
		TArray<FOverlapResult> Touch;
		FCollisionQueryParams Params(TEXT("MarsRouteStuck"), false, this);
		const UCapsuleComponent* Cap = GetCapsuleComponent();
		GetWorld()->OverlapMultiByChannel(Touch, GetActorLocation(), GetActorQuat(), ECC_Pawn,
			FCollisionShape::MakeCapsule(Cap->GetScaledCapsuleRadius() + 4.0f, Cap->GetScaledCapsuleHalfHeight() + 4.0f), Params);
		for (const FOverlapResult& O : Touch)
		{
			if (O.bBlockingHit && O.GetComponent())
			{
				UE_LOG(LogMarsSurvival, Warning, TEXT("MarsRoute   touching %s.%s at local %s"), O.GetActor() ? *O.GetActor()->GetName() : TEXT("?"), *O.GetComponent()->GetName(),
					*DevRouteXf.InverseTransformPosition(O.GetComponent()->Bounds.Origin).ToCompactString());
			}
		}
		// Which way can it not go? Sweep the real capsule 25 cm along the wanted direction and straight down.
		const FVector Want = (DevRouteXf.TransformPosition(Goal) - GetActorLocation()).GetSafeNormal();
		for (const FVector& Dir : { Want, FVector(0, 0, -1) })
		{
			FHitResult SweepHit;
			if (GetWorld()->SweepSingleByChannel(SweepHit, GetActorLocation(), GetActorLocation() + Dir * 25.0f, GetActorQuat(), ECC_Pawn, Cap->GetCollisionShape(), Params))
			{
				UE_LOG(LogMarsSurvival, Warning, TEXT("MarsRoute   sweep %s blocked by %s.%s at local %s (normal %s, start-penetrating %d)"), *Dir.ToCompactString(),
					SweepHit.GetActor() ? *SweepHit.GetActor()->GetName() : TEXT("?"), SweepHit.GetComponent() ? *SweepHit.GetComponent()->GetName() : TEXT("?"),
					*DevRouteXf.InverseTransformPosition(SweepHit.ImpactPoint).ToCompactString(), *SweepHit.ImpactNormal.ToCompactString(), SweepHit.bStartPenetrating ? 1 : 0);
			}
		}
		UE_LOG(LogMarsSurvival, Warning, TEXT("MarsRoute   velocity %s accel %s"), *GetVelocity().ToCompactString(), *GetCharacterMovement()->GetCurrentAcceleration().ToCompactString());
		DevRouteIdx = INDEX_NONE;
		return;
	}
	if (DevRouteCrouch[DevRouteIdx] && !bIsCrouched) { Crouch(); }
	if (!DevRouteCrouch[DevRouteIdx] && bIsCrouched) { UnCrouch(); }
	const FVector WorldGoal = DevRouteXf.TransformPosition(Goal);
	FVector To = (WorldGoal - GetActorLocation()).GetSafeNormal2D();
	// Like a player: to go up a ladder you walk to its foot and face the rungs.
	if (DevRouteNeedZ[DevRouteIdx] && Goal.Z - Local.Z > 100.0f)
	{
		TArray<AActor*> Ladders;
		GetCapsuleComponent()->GetOverlappingActors(Ladders, AMarsLadder::StaticClass());
		if (const AActor* Lad = ActiveLadder.IsValid() ? ActiveLadder.Get() : (Ladders.Num() > 0 ? Ladders[0] : nullptr))
		{
			To = ActiveLadder.IsValid() ? -Lad->GetActorForwardVector()
				: (Lad->GetActorLocation() + Lad->GetActorForwardVector() * 20.0f - GetActorLocation()).GetSafeNormal2D();
		}
	}
	if (Controller && !To.IsNearlyZero())
	{
		Controller->SetControlRotation(FRotator(-5.0f, To.Rotation().Yaw, 0.0f));
	}
	MoveForward(1.0f);
}
