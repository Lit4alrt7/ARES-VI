#include "World/MarsSurfaceGenerator.h"

#include "MarsSurvival.h"
#include "Items/MarsItemTypes.h"
#include "Props/MarsPropBuilder.h"
#include "Stations/MarsStoryStations.h"
#include "World/MarsTerrainGenerator.h"
#include "World/RadiationHazardZone.h"
#include "World/SurfaceBeacon.h"
#include "World/RoverTaskSite.h"
#include "World/MarsAudioLog.h"
#include "World/MarsWreck.h"
#include "Engine/World.h"
#include "Math/RandomStream.h"

namespace
{
	const TCHAR* LogRelay =
		TEXT("Relay R-3 flight recorder, final frames, Sol 97:\n")
		TEXT("> CMD 0x4F: DEORBIT BURN - AUTH: MARS DIRECTORATE / OVERSIGHT\n")
		TEXT("> CMD 0x51: PURGE ARES-IV UPLINK KEYS\n")
		TEXT("> NOTE (ops): 'Evacuation shuttle departs with five. Miller stays. Keep him talking to the AI, not to Earth.'\n")
		TEXT("The relay never burned up. Someone aimed it at the valley.");
	const TCHAR* LogDrill =
		TEXT("Ares-III drill log, core 14, depth 140.2 m:\n")
		TEXT("Brine lens breached at 139 m. Core warm to the touch. Fluorescence under UV - the cores glow when the lights are off.\n")
		TEXT("Hasegawa reports headaches. Then the dreams. Then he says the dreams are talking.\n")
		TEXT("Directorate reply: 'Continue sampling. Seal the cores. Do not report outside the program.'");
	const TCHAR* LogOutpost =
		TEXT("Ares-III commander's log, final entry (decrypted):\n")
		TEXT("They are building Ares-IV forty kilometres downwind of our drill site. I asked why. 'Long-term exposure study.'\n")
		TEXT("It is not a station. It is a petri dish with a crew in it.\n")
		TEXT("If you are reading this from Ares-IV: the quarantine is not there to protect Earth from you. It is there to keep you from telling them.");
}

AMarsSurfaceGenerator::AMarsSurfaceGenerator()
{
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

float AMarsSurfaceGenerator::Ground(AMarsTerrainGenerator* Terrain, float X, float Y) const
{
	return Terrain ? Terrain->GetHeightAtWorld(X, Y) : 0.0f;
}

AActor* AMarsSurfaceGenerator::SpawnProp(uint8 Kind, const FVector& Location, float Yaw, bool bCollision, const FLinearColor& Tint, const FVector& Extent)
{
	const FTransform Xf(FRotator(0.0f, Yaw, 0.0f), Location);
	AMarsPropBuilder* Prop = GetWorld()->SpawnActorDeferred<AMarsPropBuilder>(AMarsPropBuilder::StaticClass(), Xf, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (Prop)
	{
		Prop->Kind = static_cast<EMarsPropKind>(Kind);
		Prop->bCollision = bCollision;
		Prop->Tint = Tint;
		Prop->Extent = Extent;
		Prop->FinishSpawning(Xf);
		GeneratedActors.Add(Prop);
	}
	return Prop;
}

void AMarsSurfaceGenerator::SpawnPOI(AMarsTerrainGenerator* Terrain, const FVector2D& Where, uint8 Kind, const FString& BeaconLabel, FName Tag, FName Event,
	const FString& LockerName, const TArray<FMarsInventorySlot>& Contents, const FString& LogTitle, const FString& LogText, float HazardMsvH, float BioExposure)
{
	UWorld* World = GetWorld();
	const float Z = Ground(Terrain, Where.X, Where.Y);
	const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(-Where.Y, -Where.X)); // face the base
	SpawnProp(Kind, FVector(Where.X, Where.Y, Z), Yaw, true);

	// Survey mast + gameplay beacon (shows on the visor compass / shuttle radar).
	const FVector2D Side = FVector2D(-Where.Y, Where.X).GetSafeNormal() * 1200.0f;
	const FVector MastPos(Where.X + Side.X, Where.Y + Side.Y, Ground(Terrain, Where.X + Side.X, Where.Y + Side.Y));
	SpawnProp(static_cast<uint8>(EMarsPropKind::SurveyBeaconMast), MastPos, Yaw, true, FLinearColor(1.0f, 0.3f, 0.1f));
	const FTransform BeaconXf(FRotator::ZeroRotator, MastPos + FVector(150.0f, 0.0f, 0.0f));
	if (ASurfaceBeacon* Beacon = World->SpawnActorDeferred<ASurfaceBeacon>(ASurfaceBeacon::StaticClass(), BeaconXf, this))
	{
		Beacon->BeaconLabel = BeaconLabel;
		Beacon->BatteryCapacityWh = 1000000.0f;
		Beacon->BatteryWh = 1000000.0f;
		Beacon->RadioRangeCm = 400000.0f;
		Beacon->FinishSpawning(BeaconXf);
		GeneratedActors.Add(Beacon);
	}

	// Recovery locker (cargo rack strapped to the wreck), facing the approach.
	const FVector2D Toward = (-Where).GetSafeNormal() * 900.0f;
	const FVector LockerPos(Where.X + Toward.X, Where.Y + Toward.Y, Ground(Terrain, Where.X + Toward.X, Where.Y + Toward.Y));
	const FTransform LockerXf(FRotator(0.0f, Yaw, 0.0f), LockerPos);
	if (AMarsStorageLocker* Locker = World->SpawnActorDeferred<AMarsStorageLocker>(AMarsStorageLocker::StaticClass(), LockerXf, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
	{
		Locker->PropKind = EMarsPropKind::CargoRack;
		Locker->StationName = LockerName;
		Locker->Contents = Contents;
		Locker->Tags.Add(Tag);
		Locker->StoryEvent = Event;
		Locker->LogTitle = LogTitle;
		Locker->LogText = LogText;
		Locker->BioExposure = BioExposure;
		Locker->FinishSpawning(LockerXf);
		GeneratedActors.Add(Locker);
	}

	if (HazardMsvH > 0.0f)
	{
		const FTransform HazXf(FRotator::ZeroRotator, FVector(Where.X, Where.Y, Z));
		if (ARadiationHazardZone* HazardZone = World->SpawnActorDeferred<ARadiationHazardZone>(ARadiationHazardZone::StaticClass(), HazXf, this))
		{
			HazardZone->PeakDoseRateMsvPerHour = HazardMsvH;
			HazardZone->StormMultiplier = 4.0f;
			HazardZone->FinishSpawning(HazXf);
			GeneratedActors.Add(HazardZone);
		}
	}
}

void AMarsSurfaceGenerator::SpawnBeacon(AMarsTerrainGenerator* Terrain, const FVector2D& Where, const FString& Label)
{
	const FTransform Xf(FRotator::ZeroRotator, FVector(Where.X, Where.Y, Ground(Terrain, Where.X, Where.Y)));
	if (ASurfaceBeacon* Beacon = GetWorld()->SpawnActorDeferred<ASurfaceBeacon>(ASurfaceBeacon::StaticClass(), Xf, this))
	{
		Beacon->BeaconLabel = Label;
		Beacon->BatteryCapacityWh = 1000000.0f;
		Beacon->BatteryWh = 1000000.0f;
		Beacon->RadioRangeCm = 400000.0f;
		Beacon->FinishSpawning(Xf);
		GeneratedActors.Add(Beacon);
	}
}

void AMarsSurfaceGenerator::SpawnSite(AMarsTerrainGenerator* Terrain, const FVector2D& Where, uint8 Task, const FString& Label, FName Tag, FName Event,
	uint8 YieldItem, int32 YieldCount, float BioExposure, const FString& Line, bool bBeacon)
{
	const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(-Where.Y, -Where.X));
	const FTransform Xf(FRotator(0.0f, Yaw, 0.0f), FVector(Where.X, Where.Y, Ground(Terrain, Where.X, Where.Y)));
	if (ARoverTaskSite* Site = GetWorld()->SpawnActorDeferred<ARoverTaskSite>(ARoverTaskSite::StaticClass(), Xf, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
	{
		Site->Task = static_cast<ERoverTask>(Task);
		Site->SiteLabel = Label;
		Site->StoryEvent = Event;
		Site->YieldItem = static_cast<EMarsItemType>(YieldItem);
		Site->YieldCount = YieldCount;
		Site->BioExposure = BioExposure;
		Site->CompletionLine = Line;
		Site->Tags.Add(Tag);
		Site->FinishSpawning(Xf);
		GeneratedActors.Add(Site);
	}
	if (bBeacon)
	{
		SpawnBeacon(Terrain, Where + FVector2D(0.0f, 1100.0f), Label);
	}
}

void AMarsSurfaceGenerator::SpawnAudioLog(AMarsTerrainGenerator* Terrain, const FVector2D& Where, FName Tag, FName Event, const FString& Title, const FString& Speaker,
	float Pitch, const TArray<FString>& Lines)
{
	const FTransform Xf(FRotator(0.0f, FMath::FRandRange(0.0f, 360.0f), 0.0f), FVector(Where.X, Where.Y, Ground(Terrain, Where.X, Where.Y) + 60.0f));
	if (AMarsAudioLog* Log = GetWorld()->SpawnActorDeferred<AMarsAudioLog>(AMarsAudioLog::StaticClass(), Xf, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
	{
		Log->Title = Title;
		Log->Speaker = Speaker;
		Log->VoicePitchHz = Pitch;
		Log->Lines = Lines;
		Log->LogEvent = Event;
		Log->Tags.Add(Tag);
		Log->FinishSpawning(Xf);
		GeneratedActors.Add(Log);
	}
}

void AMarsSurfaceGenerator::GenerateSurface(AMarsTerrainGenerator* Terrain)
{
	for (AActor* A : GeneratedActors)
	{
		if (A)
		{
			A->Destroy();
		}
	}
	GeneratedActors.Reset();

	// ---- Story points of interest (distances from the base: ~0.8, 1.1 and 1.4 km) ----
	SpawnPOI(Terrain, FVector2D(-62000.0f, 47000.0f), static_cast<uint8>(EMarsPropKind::RelaySatellite), TEXT("ALPHA / R-3"), TEXT("POI_Relay"), TEXT("Log_Relay"),
		TEXT("R-3 BLACK BOX"), { { EMarsItemType::QuantumTransistor, 1 }, { EMarsItemType::SpareParts, 1 } },
		TEXT("DATA LOG // RELAY R-3 FLIGHT RECORDER"), LogRelay, 0.18f, 0.0f);
	SpawnPOI(Terrain, FVector2D(88000.0f, -64000.0f), static_cast<uint8>(EMarsPropKind::IceDrillRig), TEXT("BETA / DRILL"), TEXT("POI_Drill"), TEXT("Log_Drill"),
		TEXT("CORE STORAGE"), { { EMarsItemType::QuantumTransistor, 1 }, { EMarsItemType::BioAgentCulture, 1 }, { EMarsItemType::O2Canister, 1 } },
		TEXT("DATA LOG // ARES-III DRILL CORE 14"), LogDrill, 0.08f, 0.12f);
	SpawnPOI(Terrain, FVector2D(-105000.0f, -86000.0f), static_cast<uint8>(EMarsPropKind::AbandonedOutpost), TEXT("ARES-III"), TEXT("POI_Outpost"), TEXT("Log_Outpost"),
		TEXT("ARES-III STORES"), { { EMarsItemType::SpareParts, 2 }, { EMarsItemType::FoodRation, 2 }, { EMarsItemType::NeuroAntitoxin, 1 } },
		TEXT("DATA LOG // ARES-III COMMANDER"), LogOutpost, 0.0f, 0.0f);

	// ---- RV-1 rover job sites (12-Sol campaign) ----
	using T = ERoverTask;
	auto I = [](EMarsItemType Item) { return static_cast<uint8>(Item); };
	SpawnSite(Terrain, FVector2D(20000.0f, -6000.0f), static_cast<uint8>(T::Calibrate), TEXT("CAL-1"), TEXT("CAL_1"), TEXT("Calibrated_CAL1"), I(EMarsItemType::None), 0, 0.0f, FString(), true);
	SpawnSite(Terrain, FVector2D(34000.0f, 15000.0f), static_cast<uint8>(T::Calibrate), TEXT("CAL-2"), TEXT("CAL_2"), TEXT("Calibrated_CAL2"), I(EMarsItemType::None), 0, 0.0f, FString(), true);
	SpawnSite(Terrain, FVector2D(-30000.0f, -21000.0f), static_cast<uint8>(T::DeploySensor), TEXT("SEIS-A"), TEXT("SEIS_A"), TEXT("Seismic_A"), I(EMarsItemType::None), 0, 0.0f, FString(), true);
	SpawnSite(Terrain, FVector2D(46000.0f, -38000.0f), static_cast<uint8>(T::DeploySensor), TEXT("SEIS-B"), TEXT("SEIS_B"), TEXT("Seismic_B"), I(EMarsItemType::None), 0, 0.0f, FString(), true);
	SpawnSite(Terrain, FVector2D(-46000.0f, 28000.0f), static_cast<uint8>(T::DeploySensor), TEXT("SEIS-C"), TEXT("SEIS_C"), TEXT("Seismic_C"), I(EMarsItemType::None), 0, 0.0f, FString(), true);
	SpawnSite(Terrain, FVector2D(10000.0f, 62000.0f), static_cast<uint8>(T::Drill), TEXT("ICE-1"), TEXT("ICE_1"), TEXT("Drill_ICE1"), I(EMarsItemType::IceCoreSample), 1, 0.0f, FString(), true);
	{
		// BETA: fresh deep core from the brine lens, 25 m in front of the old rig.
		const FVector2D Beta(88000.0f, -64000.0f);
		const FVector2D Pad = Beta + (-Beta).GetSafeNormal() * 2500.0f + FVector2D(-Beta.Y, Beta.X).GetSafeNormal() * 1200.0f;
		SpawnSite(Terrain, Pad, static_cast<uint8>(T::Drill), TEXT("BETA PAD"), TEXT("DRILL_BETA"), TEXT("Drill_BETA"), I(EMarsItemType::DeepCoreSample), 2, 0.08f, FString(), false);
	}
	SpawnSite(Terrain, FVector2D(52800.0f, 30100.0f), static_cast<uint8>(T::Salvage), TEXT("LANDER WRECK"), TEXT("LANDER"), TEXT("Salvage_LANDER"), I(EMarsItemType::SpareParts), 3, 0.0f, FString(), false);

	// The deep crater: the largest bowl in the valley (Ares-III's last route).
	FVector2D Crater(-140000.0f, 60000.0f);
	if (Terrain)
	{
		// A big bowl far out: the long-range expedition (distance matters more than size).
		float BestScore = 0.0f;
		for (const FMarsCrater& C : Terrain->GetCraters())
		{
			const float Dist = C.Center.Size();
			const float Score = Dist + C.Radius * 3.0f;
			if (C.Radius > 3000.0f && Dist > 100000.0f && Dist < 160000.0f && Score > BestScore)
			{
				BestScore = Score;
				Crater = C.Center;
			}
		}
	}
	SpawnSite(Terrain, Crater, static_cast<uint8>(T::Drill), TEXT("DEEP CRATER"), TEXT("CRATER"), TEXT("Drill_CRATER"), I(EMarsItemType::DeepCoreSample), 1, 0.06f, FString(), true);

	// ---- Encrypted crew audio logs ----
	SpawnAudioLog(Terrain, FVector2D(-62000.0f, 47000.0f) + FVector2D(700.0f, -1300.0f), TEXT("LOG_R3"), TEXT("AudioLog_R3"),
		TEXT("R-3 LOCAL LOOP, SOL 96"), TEXT("OPS OFFICER R. HALE"), 108.0f,
		{ TEXT("This is Hale, Ares-III support, recording on R-3's local loop because I can't use the main channel anymore."),
		  TEXT("The Directorate pulled the drill crew's medical feed off the public net three weeks ago. They call it data hygiene."),
		  TEXT("Vasquez keeps reporting figures in the corridors. Doctor Osei says it's the alkaloid in the cores - a neurological effect. Nobody upstairs wants to hear that."),
		  TEXT("Tomorrow they want me to burn R-3 into the valley. If you're hearing this, I didn't. I brought her down soft. Somebody had to keep a copy.") });
	SpawnAudioLog(Terrain, FVector2D(88000.0f, -64000.0f) + FVector2D(-1500.0f, -900.0f), TEXT("LOG_BETA"), TEXT("AudioLog_BETA"),
		TEXT("BETA RIG, SOL 141"), TEXT("DRILL TECH M. HASEGAWA"), 136.0f,
		{ TEXT("Core fourteen came up warm. Warm. At minus seventy."),
		  TEXT("Since we opened it I hear knocking in the drill string at night. Three per second, like something tapping to get in."),
		  TEXT("Doctor Osei took my blood. She says the bug makes something that sits on the same receptors as the old psychedelics. She says the knocking is in my head."),
		  TEXT("Then why does the seismometer hear it too?") });
	SpawnAudioLog(Terrain, FVector2D(-105000.0f, -86000.0f) + FVector2D(1600.0f, 700.0f), TEXT("LOG_ARES3"), TEXT("AudioLog_ARES3"),
		TEXT("ARES-III COMMAND, SOL 188"), TEXT("CMDR E. VASQUEZ"), 98.0f,
		{ TEXT("Commander Vasquez. This is my last log from Ares-III."),
		  TEXT("Two of my people shot at things that were not there. The rounds were real. We lost the galley module to decompression."),
		  TEXT("If you see it - and you will - do not shoot it indoors. It cannot hurt you. The hull can."),
		  TEXT("I am taking the crew to the crater, where Osei thinks the brine is thickest. If we can understand it, maybe we can stop it.") });
	SpawnAudioLog(Terrain, Crater + FVector2D(1300.0f, 600.0f), TEXT("LOG_CRATER"), TEXT("AudioLog_CRATER"),
		TEXT("CRATER FLOOR, SOL 203"), TEXT("DR. A. OSEI"), 150.0f,
		{ TEXT("Osei. Crater floor. The others are... sleeping, I think. I haven't checked."),
		  TEXT("I know what it is now. The organism makes the alkaloid when it is stressed, and it is stressed in us. The creature is a pattern our brains build out of fear and that chemical."),
		  TEXT("It feels real because the body believes it. The heart rate, the panic, the pain - all real. Treat the body and it fades."),
		  TEXT("Whoever finds this: take the cores home. Print the serum. And tell them what they did to us.") });

	// ---- Crashed spacecraft (multi-section wrecks on their own flattened pads; beacons stay hidden until found) ----
	for (const FMarsWreckSite& Site : AMarsWreck::GetSites())
	{
		const FRotator Rot(0.0f, Site.Yaw, 0.0f);
		const FVector2D Center = AMarsWreck::GetLayoutCenter(Site.Kind);
		const FVector Offset = Rot.RotateVector(FVector(Center.X, Center.Y, 0.0f));
		const FVector2D Origin(Site.Location.X - Offset.X, Site.Location.Y - Offset.Y);
		const FTransform Xf(Rot, FVector(Origin.X, Origin.Y, Ground(Terrain, Site.Location.X, Site.Location.Y) + 25.0f));
		if (AMarsWreck* Wreck = GetWorld()->SpawnActorDeferred<AMarsWreck>(AMarsWreck::StaticClass(), Xf, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
		{
			Wreck->Kind = Site.Kind;
			Wreck->Tags.Add(AMarsWreck::KindTag(Site.Kind));
			Wreck->FinishSpawning(Xf);
			GeneratedActors.Add(Wreck);
		}
		const FVector BeaconAt = Xf.TransformPosition(FVector(-700.0f, -500.0f, 0.0f));
		const FTransform BeaconXf(FRotator::ZeroRotator, FVector(BeaconAt.X, BeaconAt.Y, Ground(Terrain, BeaconAt.X, BeaconAt.Y)));
		if (ASurfaceBeacon* Beacon = GetWorld()->SpawnActorDeferred<ASurfaceBeacon>(ASurfaceBeacon::StaticClass(), BeaconXf, this))
		{
			Beacon->BeaconLabel = AMarsWreck::KindName(Site.Kind);
			Beacon->BatteryCapacityWh = 1000000.0f;
			Beacon->BatteryWh = 1000000.0f;
			Beacon->RadioRangeCm = 400000.0f;
			Beacon->bAutoRegisterWithPlayer = false;
			Beacon->Tags.Add(FName(*(TEXT("BEACON_") + AMarsWreck::KindName(Site.Kind))));
			Beacon->FinishSpawning(BeaconXf);
			GeneratedActors.Add(Beacon);
		}
	}

	// ---- Basalt column formations ----
	FRandomStream Rng(Seed);
	const FVector2D Avoid[] = { FVector2D::ZeroVector, FVector2D(-62000.0f, 47000.0f), FVector2D(88000.0f, -64000.0f), FVector2D(-105000.0f, -86000.0f),
		FVector2D(20000.0f, -6000.0f), FVector2D(34000.0f, 15000.0f), FVector2D(-30000.0f, -21000.0f), FVector2D(46000.0f, -38000.0f), FVector2D(-46000.0f, 28000.0f),
		FVector2D(10000.0f, 62000.0f), FVector2D(52000.0f, 31000.0f), Crater,
		AMarsWreck::GetSites()[0].Location, AMarsWreck::GetSites()[1].Location, AMarsWreck::GetSites()[2].Location };
	int32 Placed = 0;
	for (int32 Attempt = 0; Attempt < 400 && Placed < NumBasaltFormations; ++Attempt)
	{
		const FVector2D P(Rng.FRandRange(-170000.0f, 170000.0f), Rng.FRandRange(-170000.0f, 170000.0f));
		bool bOk = P.Size() > 22000.0f;
		for (int32 i = 1; i < UE_ARRAY_COUNT(Avoid) && bOk; ++i)
		{
			bOk = FVector2D::Distance(P, Avoid[i]) > 9000.0f;
		}
		if (!bOk)
		{
			continue;
		}
		const FVector Pos(P.X, P.Y, Ground(Terrain, P.X, P.Y));
		SpawnProp(static_cast<uint8>(EMarsPropKind::BasaltColumns), Pos, Rng.FRandRange(0.0f, 360.0f), true, FLinearColor::White, FVector(P.X * 0.01f, P.Y * 0.01f, 0.0f));
		++Placed;
	}
	UE_LOG(LogMarsSurvival, Log, TEXT("Surface generated: 3 POIs, %d basalt formations, %d actors"), Placed, GeneratedActors.Num());
}
