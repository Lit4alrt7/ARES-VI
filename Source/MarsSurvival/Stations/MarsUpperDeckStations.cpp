#include "Stations/MarsUpperDeckStations.h"

#include "MarsSurvival.h"
#include "AI/AriaSubsystem.h"
#include "Base/MarsBaseModule.h"
#include "Core/MarsGameMode.h"
#include "Core/MarsHints.h"
#include "Core/MarsNarrativeDirector.h"
#include "Core/MarsTutorialManager.h"
#include "World/MarsWreck.h"
#include "Player/MarsCharacter.h"
#include "Player/PlayerBiometricsComponent.h"
#include "Props/MarsPropBuilder.h"
#include "UI/MarsMinigameWidget.h"
#include "World/MarsEnvironmentSubsystem.h"
#include "World/MarsRoofAccess.h"
#include "World/MarsSolarStormManager.h"
#include "World/MarsStationSubsystem.h"
#include "World/MarsWateringCan.h"
#include "World/RoverTaskSite.h"
#include "World/SurfaceBeacon.h"
#include "Components/PointLightComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	UAriaSubsystem* UdAria(const UObject* Ctx)
	{
		const UWorld* World = Ctx ? Ctx->GetWorld() : nullptr;
		return World ? World->GetSubsystem<UAriaSubsystem>() : nullptr;
	}

	int32 UdSol(const UObject* Ctx)
	{
		const UWorld* World = Ctx ? Ctx->GetWorld() : nullptr;
		const UMarsEnvironmentSubsystem* Env = World ? World->GetSubsystem<UMarsEnvironmentSubsystem>() : nullptr;
		return Env ? Env->GetSolNumber() : 1;
	}

	/** The KESTREL shows on the scanner as an unknown return from story Sol 6 (or in free roam) until it is resolved. */
	AMarsWreck* UdPendingKestrel(const UObject* Ctx)
	{
		const UMarsNarrativeDirector* Story = UMarsNarrativeDirector::Get(Ctx);
		if (!Story || Story->HasFired(TEXT("Located_KESTREL")) || (!Story->IsFreeRoam() && Story->GetStorySol() < 6))
		{
			return nullptr;
		}
		return AMarsWreck::FindWreck(Ctx, EMarsWreckKind::Kestrel);
	}

	FString UdCompass(float Deg)
	{
		static const TCHAR* const Points[] = { TEXT("N"), TEXT("NE"), TEXT("E"), TEXT("SE"), TEXT("S"), TEXT("SW"), TEXT("W"), TEXT("NW") };
		const int32 Index = static_cast<int32>(FMath::RoundToInt(FMath::Fmod(Deg + 360.0f, 360.0f) / 45.0f)) % 8;
		return Points[Index];
	}

	const TCHAR* UdTaskName(ERoverTask Task)
	{
		switch (Task)
		{
		case ERoverTask::Drill:     return TEXT("core drill site");
		case ERoverTask::Calibrate: return TEXT("calibration gate");
		case ERoverTask::DeploySensor: return TEXT("seismic sensor drop");
		case ERoverTask::Salvage:   return TEXT("salvage site");
		default:                    break;
		}
		return TEXT("survey site");
	}
}

// ============================================================================
// Observation Deck
// ============================================================================

AMarsObservationDeck::AMarsObservationDeck()
{
	StationName = TEXT("HORIZON SCANNER");
	PropKind = EMarsPropKind::ObservationScope;
	ConsoleSize = FVector(56.0f, 76.0f, 150.0f);
	ScreenOffset = FVector(9.0f, 0.0f, 123.0f);
	ScreenTextSize = 2.2f;
	ScreenGlow->SetLightColor(ScreenSpill(FLinearColor(0.3f, 0.9f, 0.6f)));
}

ARoverTaskSite* AMarsObservationDeck::NextSite() const
{
	ARoverTaskSite* Best = nullptr;
	float BestD = 1e12f;
	for (TActorIterator<ARoverTaskSite> It(GetWorld()); It; ++It)
	{
		if (It->IsCompleted() || Marked.Contains(FName(*It->SiteLabel)))
		{
			continue;
		}
		const float D = FVector::DistSquared2D(It->GetActorLocation(), GetActorLocation());
		if (D < BestD)
		{
			BestD = D;
			Best = *It;
		}
	}
	return Best;
}

FString AMarsObservationDeck::WeatherPage() const
{
	const UMarsEnvironmentSubsystem* Env = GetWorld()->GetSubsystem<UMarsEnvironmentSubsystem>();
	if (!Env)
	{
		return TEXT("WEATHER\nNO DATA");
	}
	if (!AMarsRoofSensor::IsWorking(this, EMarsRoofSensorRole::WeatherMast))
	{
		return TEXT("WEATHER  //  SENSOR OFFLINE\nROOF MAST DAMAGED\nOPTICAL ONLY:\n") + Env->GetWeatherName().ToUpper();
	}
	return FString::Printf(TEXT("WEATHER  //  %s\nDUST %.0f%%   VIS %.1f KM\nOUT %.0f C   SUN %+.0f DEG\nLMST %05.2f   SOL %d"),
		*Env->GetWeatherName().ToUpper(), Env->GetStormIntensity() * 100.0f, Env->GetVisibilityMeters() / 1000.0f,
		Env->GetAmbientTemperatureC(), Env->GetSunElevationDegrees(), Env->GetLocalSolarTimeHours(), Env->GetSolNumber());
}

FString AMarsObservationDeck::HorizonPage() const
{
	if (const AMarsWreck* Contact = UdPendingKestrel(this))
	{
		const FVector ToContact = Contact->GetActorLocation() - GetActorLocation();
		const float ContactBearing = FMath::RadiansToDegrees(FMath::Atan2(ToContact.Y, ToContact.X)) + 90.0f;
		return FString::Printf(TEXT("HORIZON  //  UNKNOWN RETURN\nLARGE METALLIC OBJECT\n%s  %.0f DEG  %.1f KM\n%s"),
			*UdCompass(ContactBearing), FMath::Fmod(ContactBearing + 360.0f, 360.0f), ToContact.Size2D() / 100000.0f,
			MarkProgress > 0.0f ? *FString::Printf(TEXT("RESOLVING %.0f%%"), MarkProgress / 1.5f * 100.0f) : TEXT("[HOLD E] RESOLVE CONTACT"));
	}
	const ARoverTaskSite* Site = NextSite();
	if (!Site)
	{
		return FString::Printf(TEXT("HORIZON\nALL KNOWN SITES\nSURVEYED OR MARKED (%d)"), Marked.Num());
	}
	const FVector To = Site->GetActorLocation() - GetActorLocation();
	const float Bearing = FMath::RadiansToDegrees(FMath::Atan2(To.Y, To.X)) + 90.0f;
	return FString::Printf(TEXT("HORIZON  //  NEXT SITE\n%s\n%s  %.0f DEG  %.1f KM\n%s"),
		*Site->SiteLabel, *UdCompass(Bearing), FMath::Fmod(Bearing + 360.0f, 360.0f), To.Size2D() / 100000.0f,
		MarkProgress > 0.0f ? *FString::Printf(TEXT("MARKING %.0f%%"), MarkProgress / 1.5f * 100.0f) : TEXT("[HOLD E] MARK FOR ROVER"));
}

FString AMarsObservationDeck::AlertsPage() const
{
	TArray<FString> Lines;
	Lines.Add(TEXT("ALERTS"));
	const UMarsEnvironmentSubsystem* Env = GetWorld()->GetSubsystem<UMarsEnvironmentSubsystem>();
	const UMarsSolarStormManager* Storm = UMarsSolarStormManager::Get(this);
	if (Storm && Storm->IsThreat())
	{
		Lines.Add(Storm->IsActive() ? TEXT("SOLAR STORM ACTIVE - SHELTER") : TEXT("SOLAR STORM WARNING"));
	}
	if (Env && Env->IsSolarParticleEventActive())
	{
		Lines.Add(TEXT("PARTICLE EVENT IN PROGRESS"));
	}
	if (Env && Env->GetStormIntensity() > 0.35f)
	{
		Lines.Add(FString::Printf(TEXT("DUST FRONT  %.0f%%"), Env->GetStormIntensity() * 100.0f));
	}
	for (const EMarsRoofSensorRole SensorKind : { EMarsRoofSensorRole::WeatherMast, EMarsRoofSensorRole::RelayPanel, EMarsRoofSensorRole::SolarTracker })
	{
		if (!AMarsRoofSensor::IsWorking(this, SensorKind))
		{
			Lines.Add(FString::Printf(TEXT("ROOF: %s DAMAGED"), *AMarsRoofSensor::RoleName(SensorKind)));
		}
	}
	if (Lines.Num() == 1)
	{
		Lines.Add(TEXT("NONE - SKIES CLEAR"));
	}
	return FString::Join(Lines, TEXT("\n"));
}

FString AMarsObservationDeck::GetScreenText() const
{
	switch (Page)
	{
	case 1:  return HorizonPage();
	case 2:  return AlertsPage();
	default: return WeatherPage();
	}
}

int32 AMarsObservationDeck::GetScreenStatus() const
{
	const UMarsSolarStormManager* Storm = UMarsSolarStormManager::Get(this);
	if (Storm && Storm->IsActive())
	{
		return 2;
	}
	const UMarsEnvironmentSubsystem* Env = GetWorld()->GetSubsystem<UMarsEnvironmentSubsystem>();
	return ((Storm && Storm->IsThreat()) || (Env && Env->GetStormIntensity() > 0.35f) || !AMarsRoofSensor::IsWorking(this, EMarsRoofSensorRole::WeatherMast)) ? 1 : 0;
}

FString AMarsObservationDeck::CommentFor(int32 ForPage) const
{
	const UMarsEnvironmentSubsystem* Env = GetWorld()->GetSubsystem<UMarsEnvironmentSubsystem>();
	const UMarsSolarStormManager* Storm = UMarsSolarStormManager::Get(this);
	if (ForPage == 0)
	{
		if (!AMarsRoofSensor::IsWorking(this, EMarsRoofSensorRole::WeatherMast))
		{
			return TEXT("The weather mast on the roof is down, so I'm reading the sky through the glass like it's 1890. Suit up and fix it when you can.");
		}
		if (Storm && Storm->IsThreat())
		{
			return TEXT("See that shimmer on the horizon? That's not dust. A solar storm is on its way. When I say Med-Bay, you go to the Med-Bay.");
		}
		if (Env && Env->GetStormIntensity() > 0.5f)
		{
			return FString::Printf(TEXT("Dust everywhere. Visibility's down to %.1f kilometres. If you were thinking about a drive, think again."), Env->GetVisibilityMeters() / 1000.0f);
		}
		if (Env && Env->IsNight())
		{
			return FString::Printf(TEXT("Clear night, %.0f degrees out. Look up. Earth's the bright one that isn't blinking. Somebody down there is looking back."), Env->GetAmbientTemperatureC());
		}
		return FString::Printf(TEXT("Clear sky, %.0f degrees, dust barely moving. Good day for a drive, if you're asking. You're not, but I'm telling you anyway."), Env ? Env->GetAmbientTemperatureC() : -60.0f);
	}
	if (ForPage == 1)
	{
		if (UdPendingKestrel(this))
		{
			return TEXT("There's a big return out in the western dunes that isn't on any chart. Metal, and a lot of it. Hold the button and I'll resolve it.");
		}
		if (const ARoverTaskSite* Site = NextSite())
		{
			const float Km = (Site->GetActorLocation() - GetActorLocation()).Size2D() / 100000.0f;
			return FString::Printf(TEXT("%s, a %s about %.1f kilometres out. Hold the button and I'll put a beacon on it for the rover."), *Site->SiteLabel, UdTaskName(Site->Task), Km);
		}
		return TEXT("Nothing left out there we haven't been to or marked. You've been busy. I'm a little proud, don't make it weird.");
	}
	if (Storm && Storm->IsThreat())
	{
		return TEXT("One alert that matters: the sun is about to throw a tantrum. Everything else can wait.");
	}
	return TEXT("Alerts board's quiet. Honestly, it makes me nervous when it's this quiet.");
}

void AMarsObservationDeck::Interact_Implementation(AMarsCharacter* C)
{
	if (!C)
	{
		return;
	}
	MarkProgress = 0.0f;
	Page = (Page + 1) % 3;
	Beep(C, 1.0f + Page * 0.15f);
	AMarsTutorialManager::Report(this, TEXT("ObservationScan"));
	MarsHints::Trigger(this, TEXT("ObservationDeck"));
	if (UAriaSubsystem* Aria = UdAria(this))
	{
		Aria->SayScripted(CommentFor(Page));
	}
}

void AMarsObservationDeck::InteractHold_Implementation(AMarsCharacter* C, float DeltaSeconds)
{
	if (!C || Page != 1)
	{
		return;
	}
	if (const AMarsWreck* Contact = UdPendingKestrel(this))
	{
		const double HoldNow = GetWorld()->GetTimeSeconds();
		if (HoldNow - LastHold > 0.25)
		{
			MarkProgress = 0.0f;
		}
		LastHold = HoldNow;
		MarkProgress += DeltaSeconds;
		if (MarkProgress < 1.5f)
		{
			return;
		}
		MarkProgress = 0.0f;
		UMarsNarrativeDirector::Report(this, TEXT("Located_KESTREL"));
		Beep(C, 1.6f);
		C->ShowNotification(FText::FromString(FString::Printf(TEXT("CONTACT RESOLVED: KESTREL (SV-7)  %.1f KM  -  BEACON ON YOUR COMPASS"),
			(Contact->GetActorLocation() - GetActorLocation()).Size2D() / 100000.0f)), 4.0f);
		if (UAriaSubsystem* Aria = UdAria(this))
		{
			Aria->SayScripted(TEXT("Oh, you're kidding me. That's KESTREL. A Directorate surveillance platform, SV-7. It was supposed to have burned up two years ago. It didn't. It's sitting in the western dunes, and it's still transmitting. That's where Earth's orders come from."));
		}
		return;
	}
	ARoverTaskSite* Site = NextSite();
	if (!Site)
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now - LastHold > 0.25)
	{
		MarkProgress = 0.0f;
	}
	LastHold = Now;
	MarkProgress += DeltaSeconds;
	if (MarkProgress < 1.5f)
	{
		return;
	}
	MarkProgress = 0.0f;
	Marked.Add(FName(*Site->SiteLabel));
	// A beacon on the compass for the rover run.
	const FTransform At(Site->GetActorLocation() + FVector(250.0f, 0.0f, 0.0f));
	if (ASurfaceBeacon* Beacon = GetWorld()->SpawnActorDeferred<ASurfaceBeacon>(ASurfaceBeacon::StaticClass(), At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
	{
		Beacon->BeaconLabel = TEXT("MK-") + Site->SiteLabel.Left(8);
		Beacon->FinishSpawning(At);
	}
	Beep(C, 1.6f);
	C->ShowNotification(FText::FromString(FString::Printf(TEXT("SITE MARKED: %s - BEACON ON YOUR COMPASS"), *Site->SiteLabel)), 3.5f);
	if (UAriaSubsystem* Aria = UdAria(this))
	{
		Aria->SayScripted(FString::Printf(TEXT("Marked. %s is on your compass now. Take the rover, take water, and come back to me in one piece."), *Site->SiteLabel));
	}
}

FText AMarsObservationDeck::GetInteractionPrompt_Implementation(AMarsCharacter* C) const
{
	static const TCHAR* const Next[] = { TEXT("horizon / sites"), TEXT("alerts"), TEXT("weather") };
	return FText::FromString(FString::Printf(TEXT("[E] Scanner: %s%s"), Next[Page], Page == 1 ? TEXT("   [Hold E] Mark the site for the rover") : TEXT("")));
}

// ============================================================================
// A.R.I.A. core
// ============================================================================

AMarsAriaCore::AMarsAriaCore()
{
	StationName = TEXT("A.R.I.A. CORE");
	PropKind = EMarsPropKind::AriaCoreColumn;
	ConsoleSize = FVector(150.0f, 150.0f, 280.0f);
	ScreenOffset = FVector(86.0f, 0.0f, 118.0f);
	ScreenTextSize = 2.4f;
	ScreenGlow->SetLightColor(ScreenSpill(FLinearColor(1.0f, 0.55f, 0.25f)));
}

bool AMarsAriaCore::IsBandOpen(FString* OutWhy) const
{
	const UMarsSolarStormManager* Storm = UMarsSolarStormManager::Get(this);
	if (Storm && Storm->IsActive())
	{
		if (OutWhy) { *OutWhy = TEXT("BAND BLACKED OUT - SOLAR STORM"); }
		return false;
	}
	if (!AMarsRoofSensor::IsWorking(this, EMarsRoofSensorRole::RelayPanel))
	{
		if (OutWhy) { *OutWhy = TEXT("NO CARRIER - ROOF RELAY DAMAGED"); }
		return false;
	}
	return true;
}

FString AMarsAriaCore::GetScreenText() const
{
	FString Why;
	const bool bOpen = IsBandOpen(&Why);
	return FString::Printf(TEXT("A.R.I.A. CORE\nNODES 7/7   LOAD %d%%\nRX: %s\n%s"), 38 + static_cast<int32>(FMath::Frac(GetWorld()->GetTimeSeconds() * 0.05f) * 20.0f),
		bOpen ? TEXT("DEEP-SPACE BAND OPEN") : *Why,
		Calibration > 0.0f ? *FString::Printf(TEXT("CALIBRATING %.0f%%"), Calibration / 4.0f * 100.0f) : TEXT("[E] TALK   [HOLD E] TUNE"));
}

int32 AMarsAriaCore::GetScreenStatus() const
{
	return IsBandOpen(nullptr) ? 0 : 1;
}

void AMarsAriaCore::Interact_Implementation(AMarsCharacter* C)
{
	Calibration = 0.0f;
	if (!C)
	{
		return;
	}
	AMarsTutorialManager::Report(this, TEXT("AriaCoreVisited"));
	const bool bFirst = MarsHints::Trigger(this, TEXT("AriaCore"));
	if (!bFirst)
	{
		if (AMarsGameMode* GM = GetWorld()->GetAuthGameMode<AMarsGameMode>())
		{
			GM->OpenAriaTerminal();
		}
	}
}

void AMarsAriaCore::InteractHold_Implementation(AMarsCharacter* C, float DeltaSeconds)
{
	if (!C)
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now - LastHold > 0.25)
	{
		Calibration = 0.0f;
	}
	LastHold = Now;
	FString Why;
	if (!IsBandOpen(&Why))
	{
		if (Calibration == 0.0f)
		{
			C->ShowNotification(FText::FromString(Why), 2.5f);
			if (UAriaSubsystem* Aria = UdAria(this))
			{
				Aria->SayScripted(Why.Contains(TEXT("RELAY"))
					? TEXT("Nothing on the band. The relay panel on the roof is damaged, so I'm deaf out past the atmosphere. Suit up and fix it, and I'll listen for you.")
					: TEXT("The sun is shouting over everyone right now. Wait out the storm and we'll try again."));
			}
		}
		Calibration = 0.01f;
		return;
	}
	Calibration += DeltaSeconds;
	if (FMath::Fmod(Calibration, 0.6f) < DeltaSeconds)
	{
		Beep(C, 0.8f + Calibration * 0.15f);
	}
	if (Calibration < 4.0f)
	{
		return;
	}
	Calibration = 0.0f;
	if (LastInterceptSol == UdSol(this) && Intercepts > 0)
	{
		if (UAriaSubsystem* Aria = UdAria(this))
		{
			Aria->SayScripted(TEXT("Just static and the same three satellites. The good stuff comes around once a Sol. Try me tomorrow."));
		}
		return;
	}
	LastInterceptSol = UdSol(this);
	// From Sol 7 the band carries a distress loop nobody else is listening to: the TETHYS (optional wreck).
	{
		const UMarsNarrativeDirector* Story = UMarsNarrativeDirector::Get(this);
		if (Story && !Story->HasFired(TEXT("Located_TETHYS")) && (Story->IsFreeRoam() || Story->GetStorySol() >= 7) && AMarsWreck::FindWreck(this, EMarsWreckKind::Tethys))
		{
			UMarsNarrativeDirector::Report(this, TEXT("Located_TETHYS"));
			Beep(C, 1.9f);
			C->ShowNotification(FText::FromString(TEXT("DISTRESS LOOP: TETHYS (ORBITAL TANKER)  -  BEACON ON YOUR COMPASS")), 4.0f);
			MarsHints::Trigger(this, TEXT("Intercept"));
			if (UAriaSubsystem* Aria = UdAria(this))
			{
				Aria->SayScripted(TEXT("Wait. That's not traffic, that's a distress loop. TETHYS, an orbital tanker. She came down east of us, about fourteen hundred metres out, broken in two. Their doctor packed a medical cache before the end. It's not on our list. But if you're getting worse, it's out there. I've put her on your compass."));
			}
			return;
		}
	}
	static const TCHAR* const Traffic[] =
	{
		TEXT("Got something. Ares Control, solar weather bulletin: Kp index rising, recommend shelter protocols for the next forty-eight hours. That's for us, by the way. I'll keep an eye on it."),
		TEXT("Deep Space Network, Canberra. Carrier lock on Ares-Four, telemetry nominal, and a personal note relayed for Doctor Miller: your sister says the kids drew you a rover. It has six wheels and a dog driving it. That one I'm keeping."),
		TEXT("Directorate priority traffic, partly encrypted. Relief schedule for Ares-Four remains under review. No launch window confirmed. Something about a communications hold on biological findings. I don't like the word hold."),
		TEXT("An old automated loop from the Ares-Three outpost, still bouncing off a relay: this is Ares-Three, Okafor, if anyone reads this, the cores are not sterile, repeat, not sterile. Then nothing. I'm sorry."),
		TEXT("Amateur radio, Earth. Someone in Chile has been pinging Mars every night for a year, just to say good night. Tonight it reached us. Good night, Chile."),
		TEXT("Ares Control, maintenance advisory: roof relay heat-sinks rated to minus one hundred and ten. Gee, thanks. Nice to know they think of us."),
	};
	const FString Line = Traffic[Intercepts % static_cast<int32>(UE_ARRAY_COUNT(Traffic))];
	++Intercepts;
	Beep(C, 1.7f);
	C->ShowNotification(FText::FromString(TEXT("SIGNAL INTERCEPTED - A.R.I.A. IS READING IT")), 3.0f);
	MarsHints::Trigger(this, TEXT("Intercept"));
	if (UAriaSubsystem* Aria = UdAria(this))
	{
		Aria->SayScripted(Line);
	}
}

FText AMarsAriaCore::GetInteractionPrompt_Implementation(AMarsCharacter* C) const
{
	if (Calibration > 0.02f)
	{
		return FText::FromString(FString::Printf(TEXT("Tuning the deep-space receiver... %.0f%%"), Calibration / 4.0f * 100.0f));
	}
	return FText::FromString(TEXT("[E] Talk to A.R.I.A.   [Hold E] Tune the deep-space receiver"));
}

// ============================================================================
// Oxygen garden
// ============================================================================

AMarsOxygenGarden::AMarsOxygenGarden()
{
	StationName = TEXT("O2 GARDEN");
	PropKind = EMarsPropKind::Terminal;
	ScreenTextSize = 3.0f;
	ScreenGlow->SetLightColor(ScreenSpill(FLinearColor(0.4f, 1.0f, 0.5f)));
}

bool AMarsOxygenGarden::DoneToday() const
{
	return LastSol == UdSol(this);
}

FString AMarsOxygenGarden::GetScreenText() const
{
	return DoneToday() ? TEXT("O2 GARDEN\nWATERED TODAY\nO2 OUTPUT +1.0%\nNEXT: SOL +1") : TEXT("O2 GARDEN\nSOIL DRY\nO2 OUTPUT LOW\n[E] WATER THE BEDS");
}

int32 AMarsOxygenGarden::GetScreenStatus() const
{
	return DoneToday() ? 0 : 1;
}

void AMarsOxygenGarden::Interact_Implementation(AMarsCharacter* C)
{
	if (!C)
	{
		return;
	}
	MarsHints::Trigger(this, TEXT("UpperGarden"));
	if (DoneToday())
	{
		C->ShowNotification(FText::FromString(TEXT("THE BEDS ARE STILL DAMP - WATER AGAIN TOMORROW")), 2.5f);
		Beep(C, 0.7f);
		return;
	}
	AMarsGameMode* GM = GetWorld()->GetAuthGameMode<AMarsGameMode>();
	if (!GM)
	{
		return;
	}
	AMarsWateringCan* Can = AMarsWateringCan::FindNear(this, 600.0f);
	if (Can)
	{
		Can->TakeInHand(C);
	}
	TWeakObjectPtr<AMarsOxygenGarden> WeakThis(this);
	TWeakObjectPtr<AMarsCharacter> WeakC(C);
	TWeakObjectPtr<AMarsWateringCan> WeakCan(Can);
	GM->OpenMinigame(EMarsMinigame::Watering, TEXT("UPPER DOME  //  WATER THE OXYGEN GARDEN"), [WeakThis, WeakC, WeakCan](bool bSuccess)
	{
		if (AMarsWateringCan* Held = WeakCan.Get())
		{
			Held->PutBack();
		}
		if (bSuccess && WeakThis.IsValid() && WeakC.IsValid())
		{
			WeakThis->Tended(WeakC.Get());
		}
	});
	if (UMarsMinigameWidget* Task = GM->GetMinigame())
	{
		Task->SetHeldCan(Can);
	}
	else if (Can)
	{
		Can->PutBack();
	}
}

void AMarsOxygenGarden::Tended(AMarsCharacter* C)
{
	LastSol = UdSol(this);
	// The beds breathe: a little more oxygen and a little less CO2 in every module, and a calmer you.
	if (UMarsStationSubsystem* Station = GetWorld()->GetSubsystem<UMarsStationSubsystem>())
	{
		for (AMarsBaseModule* Module : Station->GetModules())
		{
			if (Module)
			{
				Module->AddO2Fraction(0.01f);
				Module->RemoveCo2Ppm(150.0f);
			}
		}
	}
	if (UPlayerBiometricsComponent* Bio = C ? C->GetBiometrics() : nullptr)
	{
		Bio->PanicLevel = FMath::Max(Bio->PanicLevel - 0.35f, 0.0f);
		Bio->CortisolNmolL = FMath::Max(Bio->CortisolNmolL - 90.0f, 250.0f);
	}
	AMarsTutorialManager::Report(this, TEXT("OxygenGardenTended"));
	if (C)
	{
		C->ShowNotification(FText::FromString(TEXT("OXYGEN GARDEN WATERED - STATION O2 UP, CO2 DOWN. IT SMELLS LIKE RAIN.")), 4.5f);
		Beep(C, 1.6f);
	}
	if (UAriaSubsystem* Aria = UdAria(this))
	{
		Aria->SayScripted(TEXT("Oxygen's ticking up in every module. Those flowers just did more for the air than my scrubbers did all morning. Don't tell the scrubbers."));
	}
}

FText AMarsOxygenGarden::GetInteractionPrompt_Implementation(AMarsCharacter* C) const
{
	return FText::FromString(DoneToday() ? TEXT("Oxygen garden - watered today") : TEXT("[E] Water the oxygen garden (task, once per Sol: station O2 up, CO2 down)"));
}

// ============================================================================
// Crew log terminal
// ============================================================================

namespace
{
	struct FUdLog { const TCHAR* Screen; const TCHAR* Aria; };
	const FUdLog UdLogs[] =
	{
		{ TEXT("SOL 212 // OKAFOR\nMoved my things up here.\nThe lower deck hums at\nnight. Up here you can\nsee the sky. Better."),
		  TEXT("Commander Okafor's log. She liked this room. She said it was the only place on the base you could hear yourself think.") },
		{ TEXT("SOL 230 // OKAFOR\nAres-III went quiet\nagain. Directorate says\n'relay fault'. Relay\nlooks fine from here."),
		  TEXT("That's the first time she mentions Ares-Three going quiet. The relay was fine, by the way. I checked it every hour.") },
		{ TEXT("SOL 241 // OKAFOR\nCore samples from the\ncrater stored in Xeno.\nSealed twice. Petrov\nsays they're 'warm'."),
		  TEXT("Petrov thought the samples were warm. The thermometers said they weren't. I believed the thermometers. I'm not sure I should have.") },
		{ TEXT("SOL 255 // OKAFOR\nPetrov keeps hearing\nknocking in the vents.\nI told him it's the\nducts cooling. Is it?"),
		  TEXT("Knocking in the vents. Sound familiar? It's the ducts contracting at night. That's what I told Petrov too.") },
		{ TEXT("SOL 263 // OKAFOR\nEvac ordered. Miller\nstays to keep the\nstation alive. I'm\nsorry, David. Be well."),
		  TEXT("She wrote that the night before the evac. She never told you, did she? She was sorry. For what it's worth, so am I.") },
	};
}

AMarsCrewLogTerminal::AMarsCrewLogTerminal()
{
	StationName = TEXT("PERSONAL LOG");
	PropKind = EMarsPropKind::Terminal;
	ScreenTextSize = 2.4f;
	ScreenGlow->SetLightColor(ScreenSpill(FLinearColor(1.0f, 0.75f, 0.4f)));
}

FString AMarsCrewLogTerminal::GetScreenText() const
{
	if (Entry < 0)
	{
		return TEXT("PERSONAL LOG\nCMDR R. OKAFOR\n5 ENTRIES\n[E] READ");
	}
	return UdLogs[Entry].Screen;
}

void AMarsCrewLogTerminal::Interact_Implementation(AMarsCharacter* C)
{
	if (!C)
	{
		return;
	}
	Entry = (Entry + 1) % static_cast<int32>(UE_ARRAY_COUNT(UdLogs));
	Beep(C, 1.1f);
	MarsHints::Trigger(this, TEXT("CrewLogs"));
	if (!Read.Contains(Entry))
	{
		Read.Add(Entry);
		if (UAriaSubsystem* Aria = UdAria(this))
		{
			Aria->SayScripted(UdLogs[Entry].Aria);
		}
	}
}

FText AMarsCrewLogTerminal::GetInteractionPrompt_Implementation(AMarsCharacter* C) const
{
	return FText::FromString(FString::Printf(TEXT("[E] Read Commander Okafor's log (%d of %d read)"), Read.Num(), static_cast<int32>(UE_ARRAY_COUNT(UdLogs))));
}

void AMarsCrewLogTerminal::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	// The lounge light is the first to go when the infection has a hold: a stutter now and then, worse at night.
	FlickerTimer -= DeltaTime;
	if (FlickerTimer > 0.0f)
	{
		return;
	}
	FlickerTimer = FMath::FRandRange(25.0f, 60.0f);
	const AMarsCharacter* C = Cast<AMarsCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	const UPlayerBiometricsComponent* Bio = C ? C->GetBiometrics() : nullptr;
	const UMarsEnvironmentSubsystem* Env = GetWorld()->GetSubsystem<UMarsEnvironmentSubsystem>();
	if (Bio && Bio->GetStageIndex() >= 2 && C->GetCurrentModule() == ResolveModule())
	{
		if (AMarsBaseModule* Module = ResolveModule())
		{
			Module->ForceFlicker((Env && Env->IsNight()) ? 3.0f : 1.4f);
		}
	}
}
