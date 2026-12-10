#include "Core/MarsNarrativeDirector.h"
#include "Core/MarsTime.h"

#include "MarsSurvival.h"
#include "AI/AriaSubsystem.h"
#include "Audio/AriaVoiceComponent.h"
#include "Audio/MarsAudioManager.h"
#include "Base/CommRelayModule.h"
#include "Base/MarsBaseModule.h"
#include "Core/MarsTutorialManager.h"
#include "Core/MarsUserSettings.h"
#include "Items/MarsInventoryComponent.h"
#include "Player/MarsCharacter.h"
#include "Player/PlayerBiometricsComponent.h"
#include "Stations/MarsCctvBank.h"
#include "Stations/MarsPackagingUnit.h"
#include "Stations/MarsStations.h"
#include "Stations/MarsStoryStations.h"
#include "Stations/MarsRecreationStations.h"
#include "Vehicles/MarsTrackedRover.h"
#include "World/MarsAudioLog.h"
#include "World/MarsEnvironmentSubsystem.h"
#include "World/MarsHullBreach.h"
#include "World/MarsSolarStormManager.h"
#include "World/MarsStationSubsystem.h"
#include "World/MarsWreck.h"
#include "World/RoverTaskSite.h"
#include "Core/MarsGameMode.h"
#include "Props/MarsPropBuilder.h"
#include "Stations/MarsUpperDeckStations.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "World/MarsKeepsake.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	AMarsTrackedRover* FindRover(UWorld* World)
	{
		for (TActorIterator<AMarsTrackedRover> It(World); It; ++It)
		{
			return *It;
		}
		return nullptr;
	}

	ACommRelayModule* FindComm(UWorld* World)
	{
		for (TActorIterator<ACommRelayModule> It(World); It; ++It)
		{
			return *It;
		}
		return nullptr;
	}

	AMarsCharacter* PlayerChar(UWorld* World)
	{
		if (AMarsCharacter* C = Cast<AMarsCharacter>(UGameplayStatics::GetPlayerPawn(World, 0)))
		{
			return C;
		}
		const AMarsTrackedRover* Rover = Cast<AMarsTrackedRover>(UGameplayStatics::GetPlayerPawn(World, 0));
		return Rover ? Rover->GetDriver() : nullptr;
	}

	bool PlayerInModule(UWorld* World, const TCHAR* NamePart)
	{
		const AMarsCharacter* C = Cast<AMarsCharacter>(UGameplayStatics::GetPlayerPawn(World, 0));
		const AMarsBaseModule* M = C ? C->GetCurrentModule() : nullptr;
		return M && M->GetModuleName().Contains(NamePart);
	}

	bool PlayerHas(UWorld* World, EMarsItemType Type, int32 Count = 1)
	{
		const AMarsCharacter* C = PlayerChar(World);
		return C && C->GetInventory() && C->GetInventory()->GetItemCount(Type) >= Count;
	}

	void Say(UWorld* World, const TCHAR* Line)
	{
		if (UAriaSubsystem* Aria = World->GetSubsystem<UAriaSubsystem>())
		{
			Aria->SayScripted(Line);
		}
	}

	/** Force a puncture somewhere in the ring the player is not standing in (micrometeoroid / storm debris). */
	void ForceRemoteBreach(UWorld* World)
	{
		const AMarsCharacter* C = PlayerChar(World);
		for (TActorIterator<AMarsBaseModule> It(World); It; ++It)
		{
			if (It->ModuleType == EMarsModuleType::RingCorridor || (C && C->GetCurrentModule() == *It))
			{
				continue;
			}
			const FVector Center = It->GetActorLocation();
			const FVector Wall = It->GetActorTransform().TransformPosition(FVector(It->RoomSize.X * 0.2f, It->RoomSize.Y * 0.5f - 2.0f, 180.0f));
			It->TakeBallisticDamageAtLocation(4.0f, Wall);
			AMarsHullBreach::SpawnAt(World, *It, Wall, (Center - Wall).GetSafeNormal2D());
			return;
		}
	}
}

UMarsNarrativeDirector* UMarsNarrativeDirector::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UMarsNarrativeDirector>() : nullptr;
}

void UMarsNarrativeDirector::Report(const UObject* WorldContext, FName Event)
{
	UMarsNarrativeDirector* D = Get(WorldContext);
	if (!D)
	{
		return;
	}
	// Remember everything, even before the story asks for it: doing things out of order must never
	// soft-lock a later step (it completes instantly when reached).
	D->FiredEvents.Add(Event);
	if (!D->bStarted || !D->Steps.IsValidIndex(D->StepIndex))
	{
		return;
	}
	if (D->Steps[D->StepIndex].Event == Event)
	{
		D->Advance();
	}
}

void UMarsNarrativeDirector::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	BuildSteps();
	for (int32 i = 0; i < Steps.Num(); ++i)
	{
		if (Steps[i].Event == TEXT("RoverBoarded"))
		{
			EvaStepIndex = i;
			break;
		}
	}
}

AActor* UMarsNarrativeDirector::FindTagged(FName Tag) const
{
	if (const TWeakObjectPtr<AActor>* Cached = TagCache.Find(Tag))
	{
		if (Cached->IsValid())
		{
			return Cached->Get();
		}
	}
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		if (It->ActorHasTag(Tag))
		{
			TagCache.Add(Tag, *It);
			return *It;
		}
	}
	return nullptr;
}

void UMarsNarrativeDirector::BuildSteps()
{
	Steps.Reset();
	using C = EMarsChapter;
	int32 CurSol = 1;
	C CurAct = C::Isolation;
	auto Step = [this, &CurSol, &CurAct](const TCHAR* Text, FName Event, UClass* Target, FName Tag, const TCHAR* Aria, TFunction<bool(UWorld*)> Poll = nullptr) -> FMarsStoryStep&
	{
		FMarsStoryStep S;
		S.Chapter = CurAct;
		S.Sol = CurSol;
		S.Text = Text;
		S.Event = Event;
		S.TargetClass = Target;
		S.TargetTag = Tag;
		S.AriaOnComplete = Aria ? Aria : TEXT("");
		S.Poll = MoveTemp(Poll);
		Steps.Add(MoveTemp(S));
		return Steps.Last();
	};
	auto EndOfSol = [&](const TCHAR* Aria)
	{
		FMarsStoryStep& S = Step(*FString::Printf(TEXT("Sol %d is done. Get some sleep in your bunk (SEC-07 Crew Quarters)."), CurSol), TEXT("Slept"), AMarsBunkStation::StaticClass(), NAME_None, Aria);
		S.bSleep = true;
		++CurSol;
	};
	auto RoverNear = [this](FName Tag, float RadiusCm)
	{
		return [this, Tag, RadiusCm](UWorld* W)
		{
			const AMarsTrackedRover* R = FindRover(W);
			const AActor* Site = FindTagged(Tag);
			return R && Site && R->GetDriver() && FVector::Dist2D(R->GetActorLocation(), Site->GetActorLocation()) < RadiusCm;
		};
	};
	// Arrived at a wreck: in the rover or on foot.
	auto NearWreck = [this](FName Tag, float RadiusCm)
	{
		return [this, Tag, RadiusCm](UWorld* W)
		{
			const AActor* Site = FindTagged(Tag);
			const APawn* Pawn = UGameplayStatics::GetPlayerPawn(W, 0);
			return Site && Pawn && FVector::Dist2D(Pawn->GetActorLocation(), Site->GetActorLocation()) < RadiusCm;
		};
	};
	// Before a wreck run: a checkpoint, and A.R.I.A. looks the rover over.
	auto WreckPrep = [](UWorld* W, EMarsWreckKind Kind)
	{
		if (AMarsGameMode* GM = W->GetAuthGameMode<AMarsGameMode>())
		{
			GM->RequestCheckpoint(FString::Printf(TEXT("BEFORE %s"), *AMarsWreck::KindName(Kind)));
		}
		if (const AMarsTrackedRover* R = FindRover(W))
		{
			if (R->GetReadiness01() < 0.6f)
			{
				Say(W, *FString::Printf(TEXT("A.R.I.A.: Before we go: RV-1 is at %d percent readiness. The service terminal on the vehicle bay can fix most of that in a few minutes. Your call."),
					FMath::RoundToInt(R->GetReadiness01() * 100.0f)));
			}
		}
	};

	// =====================================================================================
	// ACT I - ISOLATION (Sols 1-3)
	// =====================================================================================
	CurAct = C::Isolation;

	// ---------------- Sol 1: alone ----------------
	Step(TEXT("Complete SV-4 suit training (follow the training card)."), TEXT("TutorialComplete"), nullptr, NAME_None,
		TEXT("A.R.I.A.: Suit calibration logged. Habitat nominal. Take your time today - nothing out there is in a hurry."),
		[](UWorld* W) { const AMarsTutorialManager* T = AMarsTutorialManager::Get(W); return !T || !T->IsActive(); });
	Step(TEXT("Stock up: open the supply lockers in SEC-06 Storage & Comm."), TEXT("Locker_Supply"), AMarsStorageLocker::StaticClass(), TEXT("Supply"),
		TEXT("A.R.I.A.: Inventory reconciled. Rations for forty sols. One quantum transistor - the other two went down with the relay program."));
	Step(TEXT("Inspect the RTG core in Engineering (SEC-06) - your only power source for the next 500 sols."), TEXT("Used_RtgCoreStation"), ARtgCoreStation::StaticClass(), NAME_None,
		TEXT("A.R.I.A.: Thermocouples nominal, 16 kilowatts. It will outlive both of us. That was a joke. Mostly."));
	Step(TEXT("Run a diagnostic at the Comm-Relay terminal (SEC-06)."), TEXT("CommTerminalUsed"), ACommRelayTerminal::StaticClass(), NAME_None,
		TEXT("A.R.I.A.: Uplink dark - but I am logging a repeating black-box ping on 401.5 MHz. Source: orbital relay R-3. R-3 was reported de-orbited on Sol 97. I will keep listening. The rest of the day is yours."));
	{
		FMarsStoryStep& S = Step(TEXT("Free time until 18:00. Optional Sol routine (list below) - or pass the time at the REST terminal."), NAME_None, AMarsRecConsole::StaticClass(), NAME_None,
			TEXT("A.R.I.A.: Evening, Sol 1. Night cycle soon. Thank you for keeping to the routine - out here it matters more than any instrument reading."),
			[this](UWorld* W)
			{
				const UMarsEnvironmentSubsystem* Env = W->GetSubsystem<UMarsEnvironmentSubsystem>();
				const float H = Env ? Env->GetLocalSolarTimeHours() : 12.0f;
				return (Env && (H >= 18.0f || H < 5.0f || Env->GetSolNumber() > 1)) || GetRoutineDoneCount() >= 3;
			});
		S.bDowntime = true;
	}
	EndOfSol(TEXT("A.R.I.A.: Good morning. Sol 2. The ping repeated eleven times overnight. It is not random. Today we wake up the rover."));

	// ---------------- Sol 2: the rover ----------------
	Step(TEXT("Morning check: lie on the Med-Bay diagnostic scanner (SEC-05) for a baseline scan."), TEXT("Used_DiagnosticScannerBed"), ADiagnosticScannerBed::StaticClass(), NAME_None,
		TEXT("A.R.I.A.: Baseline stored. Methaemoglobin 1.2 %, dose 14 mSv. Remember these numbers - I will."));
	Step(TEXT("Suit up (EVA Prep, SEC-02), cycle the airlock and climb into rover RV-1 at the vehicle bay outside SEC-01."), TEXT("RoverBoarded"), AMarsTrackedRover::StaticClass(), NAME_None,
		TEXT("A.R.I.A.: RV-1 'Mule' is yours. Twenty-four kilowatt-hours, pressurised cab, drill arm. Tracks are cold - take it slowly. V switches to the cab view, M opens the map."));
	Step(TEXT("Calibrate RV-1: drive through survey gate CAL-1 (follow the cyan pillar)."), TEXT("Calibrated_CAL1"), ARoverTaskSite::StaticClass(), TEXT("CAL_1"),
		TEXT("A.R.I.A.: Odometry and inclinometer zeroed against CAL-1. Track tension good."));
	Step(TEXT("Calibrate RV-1: drive through survey gate CAL-2."), TEXT("Calibrated_CAL2"), ARoverTaskSite::StaticClass(), TEXT("CAL_2"),
		TEXT("A.R.I.A.: Navigation solution locked. The rover now knows where it is better than you do. Next: the seismic network the last crew never finished."));
	Step(TEXT("Deploy seismometer SEIS-A: park on the marked pad and hold R to lower the package."), TEXT("Seismic_A"), ARoverTaskSite::StaticClass(), TEXT("SEIS_A"),
		TEXT("A.R.I.A.: SEIS-A coupled to bedrock. Background noise is low. Unusually low. As if the ground were holding its breath."));
	Step(TEXT("Deploy seismometer SEIS-B (hold R on the pad)."), TEXT("Seismic_B"), ARoverTaskSite::StaticClass(), TEXT("SEIS_B"),
		TEXT("A.R.I.A.: SEIS-B online. Two stations: I can triangulate anything louder than a footstep."));
	Step(TEXT("Drive back and dock RV-1 at the vehicle bay (it recharges there)."), TEXT("RoverDocked"), AMarsTrackedRover::StaticClass(), NAME_None,
		TEXT("A.R.I.A.: Docked and charging. Good first drive."));
	EndOfSol(TEXT("A.R.I.A.: Sol 3. The seismometers recorded something overnight. I would like you to look at it with me."));

	// ---------------- Sol 3: anomaly ----------------
	Step(TEXT("Download the overnight seismic data at the Comm-Relay terminal."), TEXT("CommTerminalUsed"), ACommRelayTerminal::StaticClass(), NAME_None,
		TEXT("A.R.I.A.: Rhythmic impacts, three per second, for forty minutes - under the BETA drill rig. And buried in the noise: corrupted telemetry packets addressed to ARES-III. They stopped transmitting 600 sols ago."));
	Step(TEXT("Deploy the third seismometer SEIS-C near the R-3 crash corridor (hold R on the pad)."), TEXT("Seismic_C"), ARoverTaskSite::StaticClass(), TEXT("SEIS_C"),
		TEXT("A.R.I.A.: Network complete. And the black-box ping is close now. Beacon ALPHA marks the wreck of R-3."));
	Step(TEXT("Drive to SURVEY BEACON ALPHA - the crashed relay R-3."), NAME_None, AMarsStorageLocker::StaticClass(), TEXT("POI_Relay"),
		TEXT("A.R.I.A.: R-3 is in one piece. Mostly. A de-orbit burn does not leave this much hardware. Someone brought it down gently."),
		RoverNear(TEXT("POI_Relay"), 9000.0f));
	Step(TEXT("Get out and recover R-3's black box from the cargo rack at the wreck."), TEXT("Log_Relay"), AMarsStorageLocker::StaticClass(), TEXT("POI_Relay"),
		TEXT("A.R.I.A.: Black box recovered, plus an intact quantum transistor. The final R-3 command was not a fault. It was a manual de-orbit, signed by the Directorate."));
	Step(TEXT("Play the encrypted audio log at the R-3 wreck."), TEXT("AudioLog_R3"), AMarsAudioLog::StaticClass(), TEXT("LOG_R3"),
		TEXT("A.R.I.A.: That voice was Ops Officer Hale. Ares-III support. He sounded frightened of the people he worked for."));
	Step(TEXT("Return to Ares-IV and dock the rover."), TEXT("RoverDocked"), AMarsTrackedRover::StaticClass(), NAME_None, nullptr);
	EndOfSol(TEXT("A.R.I.A.: Sol 4. Your blood work came back from last night's auto-scan. We should talk in the Med-Bay."));

	// =====================================================================================
	// ACT II - CONTAMINATION (Sols 4-7)
	// =====================================================================================
	CurAct = C::Contamination;

	// ---------------- Sol 4 ----------------
	Step(TEXT("Med-Bay: run the diagnostic scanner."), TEXT("Used_DiagnosticScannerBed"), ADiagnosticScannerBed::StaticClass(), NAME_None,
		TEXT("A.R.I.A.: Perchlorate in your blood. Methaemoglobin rising. The dust gets in, whatever we do. Take iodide to protect your thyroid, and keep your helmet sealed outside."));
	Step(TEXT("Take a potassium iodide dose (H to select, hold H - or use it from the inventory)."), TEXT("Took_IodinePills"), nullptr, NAME_None,
		TEXT("A.R.I.A.: Dose logged. I will remind you. You will forget. That is how this works."));
	Step(TEXT("Equipment fault: service the CO2 scrubber in the Bio-Dome (SEC-03)."), TEXT("Used_Co2ScrubberStation"), ACo2ScrubberStation::StaticClass(), NAME_None,
		TEXT("A.R.I.A.: Scrubber bed swapped. The cartridge was saturated - three weeks early. Something in the air is working harder than it should."));
	Step(TEXT("Drive to ICE-1 and drill an ice core (hold R on the drill pad)."), TEXT("Drill_ICE1"), ARoverTaskSite::StaticClass(), TEXT("ICE_1"),
		TEXT("A.R.I.A.: Core extracted. Clear ice, two point four metres. Under the scope it will not be clear."));
	Step(TEXT("Back at the bay: walk to the rear of the rover, open the cargo hatch (E) and lift out the ice core."), TEXT("RoverUnloaded"), AMarsTrackedRover::StaticClass(), NAME_None,
		TEXT("A.R.I.A.: Careful with it - both hands. Raw samples do not come inside unsealed. The packaging unit is in the airlock."));
	Step(TEXT("Seal the ice core into a containment crate at the packaging unit (SEC-01 Airlock, hold E)."), TEXT("Packaged_IceCoreSample"), AMarsPackagingUnit::StaticClass(), NAME_None, nullptr);
	Step(TEXT("Carry the crate to the Xenolab analyzer (SEC-04) and slot it into the intake (E)."), TEXT("Analysed_IceCore"), AXenoAnalyzerStation::StaticClass(), NAME_None,
		TEXT("A.R.I.A.: Dormant micro-colonies in the ice. The same organism the Ares-III drill crew wrote about. It is everywhere under us."));
	EndOfSol(TEXT("A.R.I.A.: Sol 5. Earth has finally sent something. You should read it yourself."));

	// ---------------- Sol 5 ----------------
	Step(TEXT("Comm-Relay: read the incoming message from Earth Command."), TEXT("CommTerminalUsed"), ACommRelayTerminal::StaticClass(), NAME_None,
		TEXT("A.R.I.A.: 'Remain inside. Do not approach BETA. Destroy all core samples.' The routing header is forged. That message never touched Earth - it came from the Directorate relay, the one that is supposed to be dead."));
	Step(TEXT("Read the Med-Bay medical database (SEC-05) - all of it."), TEXT("MedDbRead"), AMarsMedicalDatabase::StaticClass(), NAME_None,
		TEXT("A.R.I.A.: Now you know what I know. The pathogen, the route, the symptoms. If you start seeing things, they are symptoms. Treat them like symptoms."));
	{
		FMarsStoryStep& S = Step(TEXT("Ignore the order: drive to BETA, the Ares-III drill rig. A dust squall is coming - trust the pillar."), NAME_None, AMarsStorageLocker::StaticClass(), TEXT("POI_Drill"),
			TEXT("A.R.I.A.: Through the squall. BETA's storage rack is by the tanks."), RoverNear(TEXT("POI_Drill"), 9000.0f));
		S.OnStart = [this](UWorld* W) { StartSquall(150.0f); };
	}
	Step(TEXT("Recover the transistor and core log from BETA's storage rack."), TEXT("Log_Drill"), AMarsStorageLocker::StaticClass(), TEXT("POI_Drill"),
		TEXT("A.R.I.A.: Second transistor secured. Warning: the stored cores are biologically active. Your bio-load just rose."));
	Step(TEXT("Drill a fresh deep core at BETA's drill pad (back in the rover, hold R)."), TEXT("Drill_BETA"), ARoverTaskSite::StaticClass(), TEXT("DRILL_BETA"),
		TEXT("A.R.I.A.: One hundred and forty metres. The core is warm. I am reading movement in the brine. Seal the drawer."));
	Step(TEXT("Play the audio log left at the BETA rig."), TEXT("AudioLog_BETA"), AMarsAudioLog::StaticClass(), TEXT("LOG_BETA"), nullptr);
	Step(TEXT("Back at the bay: lift a deep core out of the rover's rear cargo hatch (E at the back)."), TEXT("RoverUnloaded"), AMarsTrackedRover::StaticClass(), NAME_None, nullptr);
	Step(TEXT("Seal the deep core into a containment crate at the packaging unit (SEC-01 Airlock, hold E)."), TEXT("Packaged_DeepCoreSample"), AMarsPackagingUnit::StaticClass(), NAME_None,
		TEXT("A.R.I.A.: Crate sealed and pressurised. Leave it until morning if you like. It is not going anywhere. I hope."));
	EndOfSol(TEXT("A.R.I.A.: Sol 6. You talked in your sleep. You said 'it is in the walls'. Let us find out what is in the core instead."));

	// ---------------- Sol 6 ----------------
	Step(TEXT("Carry the deep-core crate to the Xenolab analyzer (SEC-04) and slot it in for the assay."), NAME_None, AXenoAnalyzerStation::StaticClass(), NAME_None,
		TEXT("A.R.I.A.: Characterised. A perchlorate-breathing extremophile that secretes a neuroactive alkaloid. It is in your blood. The bioprinter can now make an anti-parasitic serum."),
		[](UWorld* W) { const UMarsStationSubsystem* S = W->GetSubsystem<UMarsStationSubsystem>(); return S && S->IsBioAgentCharacterized(); });
	Step(TEXT("Med-Bay: synthesise the ANTI-PARASITIC SERUM at the bioprinter (needs the deep-core culture vial) and collect it."), NAME_None, ABioprinterStation::StaticClass(), NAME_None,
		TEXT("A.R.I.A.: Serum printed. It will not cure you. It will buy you time."),
		[](UWorld* W) { return PlayerHas(W, EMarsItemType::AntiParasiticSerum) || W->GetSubsystem<UMarsNarrativeDirector>()->HasFired(TEXT("Took_AntiParasiticSerum")); });
	Step(TEXT("Inject the serum (inventory, or H)."), TEXT("Took_AntiParasiticSerum"), nullptr, NAME_None,
		TEXT("A.R.I.A.: Parasite load falling. Whatever you saw last night - you may see it again. Do not shoot it indoors. Please."));

	// ---- Sol 6 (v2): the KESTREL - the "dead" Directorate relay that forged Earth's orders ----
	Step(TEXT("Upper deck: on the Observation Deck scanner (SEC-11), find where the forged order came from - HORIZON page, hold E on the unknown return."), TEXT("Located_KESTREL"), AMarsObservationDeck::StaticClass(), NAME_None,
		TEXT("A.R.I.A.: KESTREL is on your compass. A dead platform does not send orders. Let us go and ask it who does."),
		[this](UWorld* W) { return HasFired(AMarsWreck::EntryEvent(EMarsWreckKind::Kestrel)); }).bAddedV2 = true;
	{
		FMarsStoryStep& S = Step(TEXT("Drive west to the KESTREL crash site (beacon KESTREL). Worn rover? Service it at the bay terminal first."), NAME_None, AMarsWreck::StaticClass(), AMarsWreck::KindTag(EMarsWreckKind::Kestrel),
			TEXT("A.R.I.A.: Look at the size of her. The breach is on this side. Suit sealed, lamp on - F - and keep an eye on the counter."),
			NearWreck(AMarsWreck::KindTag(EMarsWreckKind::Kestrel), 4500.0f));
		S.bAddedV2 = true;
		S.OnStart = [WreckPrep](UWorld* W) { WreckPrep(W, EMarsWreckKind::Kestrel); };
	}
	Step(TEXT("Go inside the KESTREL and pull the cipher core from the transmitter bay. The RTG is cracked: watch your dose and keep bulkheads between you and it."), AMarsWreck::ObjectiveEvent(EMarsWreckKind::Kestrel), AMarsWreckObjective::StaticClass(), TEXT("OBJ_KESTREL"),
		nullptr).bAddedV2 = true;
	Step(TEXT("Get out of the KESTREL: the trunk you came in by has collapsed. Take the maintenance trunk to the hull rupture (orange mast)."), AMarsWreck::EscapeEvent(EMarsWreckKind::Kestrel), AMarsPropBuilder::StaticClass(), TEXT("EXIT_KESTREL"),
		TEXT("A.R.I.A.: You're out. You're out. Okay. The cipher core has the Directorate's key tables in it - every rewritten message, every forged order. Let's go home.")).bAddedV2 = true;
	Step(TEXT("Return to Ares-IV and dock the rover."), TEXT("RoverDocked"), AMarsTrackedRover::StaticClass(), NAME_None, nullptr).bAddedV2 = true;
	{
		FMarsStoryStep& S = Step(TEXT("Motion on CAM-06 (Xenolab). Go and check the Xenolab yourself."), NAME_None, AXenoAnalyzerStation::StaticClass(), NAME_None,
			TEXT("A.R.I.A.: Nothing on my sensors. Nothing in the room. I am sorry. Your eyes are not lying to you on purpose."),
			[](UWorld* W) { return PlayerInModule(W, TEXT("XENO")); });
		S.OnStart = [this](UWorld* W)
		{
			ForceEncounter();
			for (TActorIterator<AMarsCctvBank> It(W); It; ++It)
			{
				It->SpawnFeedGhost(It->FindFeed(TEXT("XENO")));
				break;
			}
		};
	}
	EndOfSol(TEXT("A.R.I.A.: Sol 7. Long drive today. Pack O2 - the Ares-III outpost is fourteen hundred metres out, and the crater beyond it further still."));

	// ---------------- Sol 7: long-range expedition ----------------
	Step(TEXT("Top up your suit at the O2 refill station (EVA Prep, SEC-02)."), TEXT("Used_O2RefillStation"), AO2RefillStation::StaticClass(), NAME_None, nullptr);
	Step(TEXT("Long-range expedition: drive to the abandoned ARES-III outpost."), NAME_None, AMarsStorageLocker::StaticClass(), TEXT("POI_Outpost"),
		TEXT("A.R.I.A.: ARES-III. Half buried. Their stores rack is still standing."), RoverNear(TEXT("POI_Outpost"), 9000.0f));
	Step(TEXT("Investigate the ARES-III stores and read the commander's log."), TEXT("Log_Outpost"), AMarsStorageLocker::StaticClass(), TEXT("POI_Outpost"),
		TEXT("A.R.I.A.: They knew. Ares-IV was placed downwind of the drill site on purpose. 'Long-term exposure study.'"));
	Step(TEXT("Play Commander Vasquez's audio log at the outpost."), TEXT("AudioLog_ARES3"), AMarsAudioLog::StaticClass(), TEXT("LOG_ARES3"), nullptr);
	{
		FMarsStoryStep& S = Step(TEXT("Follow the Ares-III crew's last route: drive down into the DEEP CRATER."), NAME_None, ARoverTaskSite::StaticClass(), TEXT("CRATER"),
			TEXT("A.R.I.A.: Crater floor. Radiation is higher down here, and the ground is warm. They came here to die, or to find out why."), RoverNear(TEXT("CRATER"), 6000.0f));
		S.OnStart = [this](UWorld* W) { StartSquall(110.0f); };
	}
	Step(TEXT("Drill a subsurface core at the crater floor (hold R on the pad)."), TEXT("Drill_CRATER"), ARoverTaskSite::StaticClass(), TEXT("CRATER"),
		TEXT("A.R.I.A.: Core secured. And something else: a recorder, still transmitting. It is right beside you."));
	Step(TEXT("Play the last Ares-III audio log at the crater."), TEXT("AudioLog_CRATER"), AMarsAudioLog::StaticClass(), TEXT("LOG_CRATER"),
		TEXT("A.R.I.A.: Dr. Osei understood it before the end. The creature is a symptom. Hold on to that."));
	Step(TEXT("Return to Ares-IV and dock the rover. Do not stop in the dark."), TEXT("RoverDocked"), AMarsTrackedRover::StaticClass(), NAME_None, nullptr);
	EndOfSol(TEXT("A.R.I.A.: Sol 8. Solar observatories on Earth flagged an active region turning toward Mars. I do not like the look of the X-ray flux."));

	// =====================================================================================
	// ACT III - SYSTEMIC COLLAPSE (Sols 8-11)
	// =====================================================================================
	CurAct = C::Collapse;

	// ---------------- Sol 8: the storm ----------------
	{
		FMarsStoryStep& S = Step(TEXT("SOLAR STORM INBOUND: raise the EM storm shield at the Engineering grid terminal (hold E)."), NAME_None, AMarsPowerRoutingTerminal::StaticClass(), NAME_None,
			TEXT("A.R.I.A.: Shield up. Now get to the Med-Bay - it has the deepest water shielding."),
			[](UWorld* W) { const UMarsStationSubsystem* S = W->GetSubsystem<UMarsStationSubsystem>(); return S && S->IsEmShieldUp(); });
		S.OnStart = [](UWorld* W) { if (UMarsSolarStormManager* Storm = UMarsSolarStormManager::Get(W)) { if (!Storm->IsThreat()) { Storm->TriggerStorm(); } } };
	}
	Step(TEXT("Shelter in the Med-Bay until the proton storm passes."), NAME_None, ADiagnosticScannerBed::StaticClass(), NAME_None,
		TEXT("A.R.I.A.: Storm subsiding. Something tore through the hull while it raged - I am reading a pressure drop."),
		[](UWorld* W) { const UMarsSolarStormManager* Storm = UMarsSolarStormManager::Get(W); return !Storm || !Storm->IsThreat(); });
	{
		FMarsStoryStep& S = Step(TEXT("HULL BREACH: find the whistling puncture and seal it with the weld/sealant gun (2)."), NAME_None, AMarsHullBreach::StaticClass(), NAME_None,
			TEXT("A.R.I.A.: Pressure holding. You did well."),
			[](UWorld* W)
			{
				for (TActorIterator<AMarsHullBreach> It(W); It; ++It)
				{
					if (!It->IsSealed()) { return false; }
				}
				return true;
			});
		S.OnStart = [](UWorld* W) { ForceRemoteBreach(W); };
	}
	Step(TEXT("Scan yourself on the diagnostic bed - the storm dose matters."), TEXT("Used_DiagnosticScannerBed"), ADiagnosticScannerBed::StaticClass(), NAME_None,
		TEXT("A.R.I.A.: Methaemoglobin climbing. Print methylene blue. Do not wait until your lips turn grey."));
	Step(TEXT("Treat the methaemoglobinaemia: inject methylene blue (print it at the bioprinter if you have none)."), TEXT("Took_MethyleneBlueCartridge"), ABioprinterStation::StaticClass(), NAME_None,
		TEXT("A.R.I.A.: Better. Your blood is red again. Sleep tonight. Real sleep."));
	EndOfSol(TEXT("A.R.I.A.: Sol 9. The cameras recorded something walking the ring at three in the morning. I have checked the logs four times. You were asleep."));

	// ---------------- Sol 9: madness ----------------
	{
		FMarsStoryStep& S = Step(TEXT("Check the CCTV bank in Command (SEC-07)."), TEXT("Used_MarsCctvBank"), AMarsCctvBank::StaticClass(), NAME_None,
			TEXT("A.R.I.A.: Motion sensors show nothing. The cameras show... you. Standing in J-2 at 03:12. You do not remember, do you?"));
		S.OnStart = [](UWorld* W) { for (TActorIterator<AMarsCctvBank> It(W); It; ++It) { It->SpawnFeedGhost(1); break; } };
	}
	{
		FMarsStoryStep& S = Step(TEXT("Walk the ring to junction J-2. Something is in the vents."), NAME_None, nullptr, NAME_None,
			TEXT("A.R.I.A.: Breathe. Count to ten. It is gone. It was never there."),
			[](UWorld* W) { return PlayerInModule(W, TEXT("J-2")); });
		S.OnStart = [this](UWorld* W) { ForceEncounter(); };
	}
	Step(TEXT("Comm-Relay: start decrypting the Directorate traffic stored in R-3's black box."), TEXT("CommTerminalUsed"), ACommRelayTerminal::StaticClass(), NAME_None,
		TEXT("A.R.I.A.: The cipher is strong. I can break it overnight - if the uplink gets the RTG's full output. That means taking power from life support."));
	{
		FMarsStoryStep& S = Step(TEXT("DECIDE at the Engineering grid terminal: route the RTG to UPLINK (decrypt tonight) or LIFE SUPPORT (protect yourself)."), NAME_None, AMarsPowerRoutingTerminal::StaticClass(), NAME_None,
			nullptr,
			[](UWorld* W)
			{
				const UMarsStationSubsystem* S = W->GetSubsystem<UMarsStationSubsystem>();
				const FString Route = S ? S->GetPowerRouteName() : FString();
				if (Route.Contains(TEXT("UPLINK")))
				{
					UMarsNarrativeDirector::Report(W, TEXT("Choice_Decrypt"));
					Say(W, TEXT("A.R.I.A.: Uplink priority. The heaters will dim and the scrubbers will slow. I will have the truth by morning. Stay warm."));
					return true;
				}
				if (Route.Contains(TEXT("LIFE SUPPORT")))
				{
					UMarsNarrativeDirector::Report(W, TEXT("Choice_LifeSupport"));
					Say(W, TEXT("A.R.I.A.: Life support it is. You chose to live first. The decryption will take two nights instead of one - I will work slowly, in the background."));
					return true;
				}
				return false;
			});
		(void)S;
	}
	EndOfSol(nullptr);

	// ---------------- Sol 10: the truth ----------------
	Step(TEXT("Comm-Relay: read the decrypted Directorate file."), TEXT("CommTerminalUsed"), ACommRelayTerminal::StaticClass(), NAME_None,
		TEXT("A.R.I.A.: ARES-IV PROGRAM, CLASSIFICATION BLACK. 'Subject Miller to remain on station for full exposure course. Relay R-3 de-orbited to sever independent uplink. Evacuation of the other five crew to be presented as a staffing decision.' You were never stranded. You were kept."));
	Step(TEXT("You need parts for the transceiver: drive to the crashed LANDER and salvage it (hold R at the wreck)."), TEXT("Salvage_LANDER"), ARoverTaskSite::StaticClass(), TEXT("LANDER"),
		TEXT("A.R.I.A.: Salvage stowed: fibre, boards, a cryo-pump. Enough to rebuild the transceiver."));

	// ---- Sol 10 (v2): the MERIDIAN - Ares-III's supply ship, and the waveguide in its engine room ----
	{
		FMarsStoryStep& S = Step(TEXT("The lander's cryo-pump is cracked and its waveguide is slag. Drive south to the MERIDIAN, Ares-III's crashed supply ship (beacon MERIDIAN)."), NAME_None, AMarsWreck::StaticClass(), AMarsWreck::KindTag(EMarsWreckKind::Meridian),
			TEXT("A.R.I.A.: There she is. On her side in the sand. The cargo breach is your way in. Stay close to the walls, and talk to me."),
			NearWreck(AMarsWreck::KindTag(EMarsWreckKind::Meridian), 4800.0f));
		S.bAddedV2 = true;
		S.OnStart = [WreckPrep](UWorld* W)
		{
			UMarsNarrativeDirector::Report(W, TEXT("Located_MERIDIAN"));
			Say(W, TEXT("A.R.I.A.: Bad news: that cryo-pump is cracked, and the waveguide's melted. Good news, sort of: the Meridian went down a kilometre south of us. Her engine room has both. Her reactor is open. I've put her on your compass."));
			WreckPrep(W, EMarsWreckKind::Meridian);
		};
	}
	Step(TEXT("Get through the MERIDIAN to its engine room and pull the waveguide and cryo-pump. The reactor shield is split: be quick, use the walls."), AMarsWreck::ObjectiveEvent(EMarsWreckKind::Meridian), AMarsWreckObjective::StaticClass(), TEXT("OBJ_MERIDIAN"),
		nullptr).bAddedV2 = true;
	Step(TEXT("Get out of the MERIDIAN through the coolant trunk - the engine access has folded in. Follow the orange mast."), AMarsWreck::EscapeEvent(EMarsWreckKind::Meridian), AMarsPropBuilder::StaticClass(), TEXT("EXIT_MERIDIAN"),
		TEXT("A.R.I.A.: Out. Breathe. That's everything the transceiver needs. Scan yourself tonight - that reactor was not kind to you.")).bAddedV2 = true;
	Step(TEXT("Back at the bay: take the salvage out of the rover's rear cargo hatch (E at the back)."), TEXT("RoverUnloaded"), AMarsTrackedRover::StaticClass(), NAME_None, nullptr);
	Step(TEXT("Eat and drink something (you have not, have you?)."), NAME_None, nullptr, NAME_None, nullptr,
		[this](UWorld* W) { return HasFired(TEXT("Took_FoodRation")) || HasFired(TEXT("Took_ChlorellaPaste")) || HasFired(TEXT("Took_WaterPouch")); });
	EndOfSol(TEXT("A.R.I.A.: Sol 11. The communications window opens tomorrow at dawn. Today we build the transmitter. Tonight - tonight will be hard."));

	// ---------------- Sol 11: assembly ----------------
	Step(TEXT("Install the quantum transistors at the Comm-Relay terminal."), NAME_None, ACommRelayTerminal::StaticClass(), NAME_None,
		TEXT("A.R.I.A.: Transistor bank complete. The transceiver itself is still damaged."),
		[](UWorld* W) { const ACommRelayModule* Comm = FindComm(W); return Comm && Comm->AreTransistorsInstalled(); });
	Step(TEXT("Repair the transceiver with spare parts (Comm-Relay terminal)."), NAME_None, ACommRelayTerminal::StaticClass(), NAME_None,
		TEXT("A.R.I.A.: Transceiver integrity acceptable. Tomorrow we align the dish and tell them everything."),
		[](UWorld* W) { const ACommRelayModule* Comm = FindComm(W); return Comm && Comm->TransceiverIntegrity >= 0.6f; });
	{
		FMarsStoryStep& S = Step(TEXT("Something knows what you are about to do. Make it to your bunk."), TEXT("Slept"), AMarsBunkStation::StaticClass(), NAME_None,
			TEXT("A.R.I.A.: Sol 12. You made it through the night. The window is open. Let us finish this."));
		S.bSleep = true;
		S.OnStart = [this](UWorld* W) { ForceEncounter(); };
		++CurSol;
	}

	// =====================================================================================
	// ACT IV - CLIMAX (Sol 12)
	// =====================================================================================
	CurAct = C::Climax;
	{
		FMarsStoryStep& S = Step(TEXT("A storm front is coming with the window. Align the dish: hold E at the alignment terminal until calibration reaches 100 %."), NAME_None, ADishAlignmentTerminal::StaticClass(), NAME_None,
			TEXT("A.R.I.A.: Dish locked on Earth. Open civilian band. Everything we found is queued. Say the word."),
			[](UWorld* W) { const ACommRelayModule* Comm = FindComm(W); return Comm && Comm->IsReadyToTransmit(); });
		S.OnStart = [this](UWorld* W)
		{
			ForceEncounter();
			if (UMarsSolarStormManager* Storm = UMarsSolarStormManager::Get(W)) { if (!Storm->IsThreat()) { Storm->TriggerStorm(); } }
		};
	}
	Step(TEXT("Transmit the truth about Ares-IV to Earth (Comm-Relay terminal)."), NAME_None, ACommRelayTerminal::StaticClass(), NAME_None,
		TEXT("A.R.I.A.: Transmission acknowledged by three ground stations. It is public now. Whatever they decide, they cannot pretend they did not know."),
		[](UWorld* W) { const UMarsStationSubsystem* S = W->GetSubsystem<UMarsStationSubsystem>(); return S && S->HasEarthContact(); });
}

void UMarsNarrativeDirector::EnterStep()
{
	if (!Steps.IsValidIndex(StepIndex))
	{
		return;
	}
	FMarsStoryStep& S = Steps[StepIndex];
	// Repeatable actions must happen again for this step (not count from earlier).
	static const FName Repeatable[] = { TEXT("CommTerminalUsed"), TEXT("Slept"), TEXT("RoverDocked"), TEXT("RoverUnloaded"), TEXT("RoverBoarded"),
		TEXT("Used_DiagnosticScannerBed"), TEXT("Used_O2RefillStation"), TEXT("Used_Co2ScrubberStation"), TEXT("Used_MarsCctvBank"),
		TEXT("Took_IodinePills"), TEXT("Took_MethyleneBlueCartridge"), TEXT("Took_FoodRation"), TEXT("Took_WaterPouch"), TEXT("Took_ChlorellaPaste") };
	for (const FName& R : Repeatable)
	{
		if (S.Event == R)
		{
			S.bAcceptPriorEvent = false;
			FiredEvents.Remove(S.Event);
		}
	}
	if (S.Event == NAME_None && S.Text.StartsWith(TEXT("Eat and drink")))
	{
		FiredEvents.Remove(TEXT("Took_FoodRation"));
		FiredEvents.Remove(TEXT("Took_ChlorellaPaste"));
		FiredEvents.Remove(TEXT("Took_WaterPouch"));
	}
	if (S.OnStart)
	{
		S.OnStart(GetWorld());
	}
}

bool UMarsNarrativeDirector::IsEvaAuthorized() const
{
	if (bFreeRoam || FParse::Param(FCommandLine::Get(), TEXT("EvaUnlocked")))
	{
		return true;
	}
	return EvaStepIndex != INDEX_NONE && StepIndex >= EvaStepIndex;
}

FString UMarsNarrativeDirector::GetEvaLockReason() const
{
	return FString::Printf(TEXT("EVA LOCKED: ATMOSPHERIC CALIBRATION & SURFACE CLEARANCE REQUIRED. CURRENT TASK: %s"), *GetObjectiveText().ToUpper());
}

bool UMarsNarrativeDirector::IsSleepAllowed() const
{
	return bFreeRoam || IsCurrentStepSleep() || !Steps.IsValidIndex(StepIndex);
}

void UMarsNarrativeDirector::StartStory()
{
	bStarted = true;
	EnterStep();
	ObjectiveFlash = 1.0f;
	RefreshTarget();
}

void UMarsNarrativeDirector::SetStepIndex(int32 Index)
{
	StepIndex = FMath::Clamp(Index, 0, Steps.Num());
	bStarted = true;
	RefreshTarget();
}

int32 UMarsNarrativeDirector::MigrateLegacyStep(int32 LegacyIndex) const
{
	// Walk the current list counting only the steps that existed before; the Nth old step is where we resume.
	int32 Old = 0;
	for (int32 i = 0; i < Steps.Num(); ++i)
	{
		if (Steps[i].bAddedV2)
		{
			continue;
		}
		if (Old == LegacyIndex)
		{
			return i;
		}
		++Old;
	}
	return Steps.Num();
}

EMarsChapter UMarsNarrativeDirector::GetChapter() const
{
	if (bFreeRoam)
	{
		return EMarsChapter::FreeRoam;
	}
	return Steps.IsValidIndex(StepIndex) ? Steps[StepIndex].Chapter : EMarsChapter::FreeRoam;
}

int32 UMarsNarrativeDirector::GetStorySol() const
{
	return Steps.IsValidIndex(StepIndex) ? Steps[StepIndex].Sol : 12;
}

FString UMarsNarrativeDirector::GetChapterTitle() const
{
	const int32 Sol = GetStorySol();
	switch (GetChapter())
	{
	case EMarsChapter::Isolation:     return FString::Printf(TEXT("ACT I  //  ISOLATION  -  SOL %d / 12"), Sol);
	case EMarsChapter::Contamination: return FString::Printf(TEXT("ACT II  //  CONTAMINATION  -  SOL %d / 12"), Sol);
	case EMarsChapter::Collapse:      return FString::Printf(TEXT("ACT III  //  COLLAPSE  -  SOL %d / 12"), Sol);
	case EMarsChapter::Climax:        return TEXT("ACT IV  //  THE UPLINK  -  SOL 12");
	default:                          return TEXT("FREE ROAM  //  SURVIVE");
	}
}

FString UMarsNarrativeDirector::GetObjectiveText() const
{
	if (bFreeRoam || !Steps.IsValidIndex(StepIndex))
	{
		return GetFreeRoamOrder();
	}
	return Steps[StepIndex].Text;
}

namespace
{
	struct FRoutineDef { const TCHAR* Event; const TCHAR* Label; };
	const FRoutineDef RoutineDefs[] =
	{
		{ TEXT("Routine_Exercise"), TEXT("Work out on the exercise rig (SEC-07)") },
		{ TEXT("Routine_Hydro"),    TEXT("Tend & harvest the hydroponics (SEC-03 Bio-Dome)") },
		{ TEXT("Routine_Arcade"),   TEXT("Rec console: play a run of REGOLITH RUN (SEC-07)") },
		{ TEXT("Routine_Mail"),     TEXT("Rec console: read your mail from Earth") },
	};

	const TCHAR* FreeRoamOrders[] =
	{
		TEXT("FREE ROAM: Earth knows. Survive until the rescue ship arrives - keep the scrubbers serviced, eat, sleep, treat your symptoms."),
		TEXT("FREE ROAM: drill new cores anywhere the valley looks interesting and feed the bioprinter. Stockpile serum."),
		TEXT("FREE ROAM: keep the hull airtight and the RTG routed for the night. Patch every breach."),
		TEXT("FREE ROAM: explore the valley in RV-1 - the crater rim, the old seismic net, the lander field. Mind the battery."),
	};
}

TArray<FString> UMarsNarrativeDirector::GetStoryLinesSoFar() const
{
	TArray<FString> Lines;
	const int32 End = bFreeRoam ? Steps.Num() : FMath::Min(StepIndex, Steps.Num());
	for (int32 i = 0; i < End; ++i)
	{
		if (!Steps[i].AriaOnComplete.IsEmpty())
		{
			Lines.Add(Steps[i].AriaOnComplete);
		}
	}
	return Lines;
}

TArray<FString> UMarsNarrativeDirector::GetMissionLog() const
{
	TArray<FString> Out;
	// Objectives, by Sol. The routine / sleep beats are bookkeeping, not mission entries.
	const int32 Last = bFreeRoam ? Steps.Num() - 1 : FMath::Min(StepIndex, Steps.Num() - 1);
	int32 LastSol = INDEX_NONE;
	for (int32 i = 0; i <= Last; ++i)
	{
		const FMarsStoryStep& S = Steps[i];
		const bool bCurrent = i == StepIndex && !bFreeRoam;
		if ((S.bDowntime || S.bSleep) && !bCurrent)
		{
			continue;
		}
		if (S.Sol != LastSol)
		{
			Out.Add(FString::Printf(TEXT("#SOL %d"), S.Sol));
			LastSol = S.Sol;
		}
		Out.Add(FString::Printf(TEXT("%s %s"), bCurrent ? TEXT("[>]") : TEXT("[x]"), *S.Text));
	}
	if (bFreeRoam)
	{
		Out.Add(TEXT("#FREE ROAM"));
		Out.Add(TEXT("[>] ") + GetFreeRoamOrder());
	}

	// Expedition record: what is out there and what you brought back.
	TArray<FString> Field;
	if (HasFired(TEXT("RoverBoarded")))
	{
		Field.Add(FString::Printf(TEXT("RV-1 rover driven%s%s"), HasFired(TEXT("RoverServiced")) ? TEXT(", serviced") : TEXT(""), HasFired(TEXT("RoverUnloaded")) ? TEXT(", cargo unloaded") : TEXT("")));
	}
	for (const TCHAR* Site : { TEXT("KESTREL"), TEXT("MERIDIAN"), TEXT("TETHYS") })
	{
		if (HasFired(FName(*FString::Printf(TEXT("Located_%s"), Site))))
		{
			Field.Add(FString::Printf(TEXT("Wreck site %s located and surveyed"), Site));
		}
	}
	if (HasFired(TEXT("Analysed_IceCore")))
	{
		Field.Add(TEXT("Ice core analysed at the Xenolab"));
	}
	if (HasFired(TEXT("Analysed_DeepCore")))
	{
		Field.Add(TEXT("Deep core analysed at the Xenolab"));
	}
	if (HasFired(TEXT("ReachedUpperDeck")))
	{
		Field.Add(TEXT("Upper deck reached"));
	}
	if (Field.Num() > 0)
	{
		Out.Add(TEXT("#EXPEDITION RECORD"));
		for (const FString& F : Field)
		{
			Out.Add(TEXT("- ") + F);
		}
	}

	if (LogTitles.Num() > 0)
	{
		Out.Add(FString::Printf(TEXT("#RECOVERED LOGS (%d)"), LogTitles.Num()));
		for (const FString& T : LogTitles)
		{
			Out.Add(TEXT("- ") + T);
		}
	}

	TArray<FString> Personal;
	for (const EMarsKeepsake K : { EMarsKeepsake::MotherLetter, EMarsKeepsake::NieceDrawing, EMarsKeepsake::ConsentForm })
	{
		if (HasFired(AMarsKeepsake::GetEvent(K)))
		{
			Personal.Add(TEXT("- ") + AMarsKeepsake::GetTitle(K));
		}
	}
	if (Personal.Num() > 0)
	{
		Out.Add(TEXT("#PERSONAL"));
		Out.Append(Personal);
	}
	return Out;
}

bool UMarsNarrativeDirector::IsTruthRevealed() const
{
	return GetStoryLinesSoFar().ContainsByPredicate([](const FString& L) { return L.Contains(TEXT("CLASSIFICATION BLACK")); });
}

FString UMarsNarrativeDirector::GetFreeRoamOrder() const
{
	return FreeRoamOrders[FreeRoamOrder % UE_ARRAY_COUNT(FreeRoamOrders)];
}

void UMarsNarrativeDirector::StartFreeRoam()
{
	bFreeRoam = true;
	StepIndex = Steps.Num();
	ObjectiveFlash = 1.0f;
	CachedTarget.Reset();
	Say(GetWorld(), TEXT("A.R.I.A.: Rescue is fourteen months out. The station is yours. So is the valley. Let us stay alive long enough to meet them."));
}

void UMarsNarrativeDirector::TickFreeRoam(float DeltaTime)
{
	// Rotate the standing orders every in-game Sol-third so the HUD keeps suggesting something to do.
	FreeRoamTimer += DeltaTime;
	if (FreeRoamTimer > 600.0f)
	{
		FreeRoamTimer = 0.0f;
		++FreeRoamOrder;
		ObjectiveFlash = 1.0f;
	}
}

TArray<FMarsRoutineItem> UMarsNarrativeDirector::GetRoutine() const
{
	TArray<FMarsRoutineItem> Out;
	for (const FRoutineDef& D : RoutineDefs)
	{
		FMarsRoutineItem Item;
		Item.Label = D.Label;
		Item.bDone = FiredEvents.Contains(FName(D.Event));
		Out.Add(Item);
	}
	return Out;
}

int32 UMarsNarrativeDirector::GetRoutineDoneCount() const
{
	int32 N = 0;
	for (const FRoutineDef& D : RoutineDefs)
	{
		N += FiredEvents.Contains(FName(D.Event)) ? 1 : 0;
	}
	return N;
}

void UMarsNarrativeDirector::Advance()
{
	if (!Steps.IsValidIndex(StepIndex))
	{
		return;
	}
	const FMarsStoryStep& Done = Steps[StepIndex];
	if (!Done.AriaOnComplete.IsEmpty())
	{
		Say(GetWorld(), *Done.AriaOnComplete);
	}
	const EMarsChapter OldChapter = Done.Chapter;
	++StepIndex;
	EnterStep();
	ObjectiveFlash = 1.0f;
	RefreshTarget();
	UE_LOG(LogMarsSurvival, Log, TEXT("Story step %d / %d (Sol %d): %s"), StepIndex, Steps.Num(), GetStorySol(), *GetObjectiveText());

	if (AMarsCharacter* Player = PlayerChar(GetWorld()))
	{
		Player->ShowNotification(FText::FromString(GetChapter() != OldChapter ? GetChapterTitle() : TEXT("OBJECTIVE UPDATED")), 4.0f);
	}
}

void UMarsNarrativeDirector::RefreshTarget()
{
	CachedTarget.Reset();
	if (bFreeRoam || !Steps.IsValidIndex(StepIndex) || !Steps[StepIndex].TargetClass)
	{
		return;
	}
	const FMarsStoryStep& S = Steps[StepIndex];
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	float Best = TNumericLimits<float>::Max();
	for (TActorIterator<AActor> It(GetWorld(), S.TargetClass); It; ++It)
	{
		if (S.TargetTag != NAME_None && !It->ActorHasTag(S.TargetTag))
		{
			continue;
		}
		const AMarsStorageLocker* Locker = Cast<AMarsStorageLocker>(*It);
		if (Locker && Locker->bOpened)
		{
			continue;
		}
		const AMarsHullBreach* Breach = Cast<AMarsHullBreach>(*It);
		if (Breach && Breach->IsSealed())
		{
			continue;
		}
		// Never mark the vehicle you are sitting in.
		if (*It == Player)
		{
			continue;
		}
		const float D = Player ? FVector::DistSquared(Player->GetActorLocation(), It->GetActorLocation()) : 0.0f;
		if (D < Best)
		{
			Best = D;
			CachedTarget = *It;
		}
	}
}

// ----------------------------------------------------------------------------
// Audio logs
// ----------------------------------------------------------------------------

void UMarsNarrativeDirector::PlayAudioLog(const FString& Title, const FString& Speaker, const TArray<FString>& Lines, float PitchHz, FName Event)
{
	AudioLog = FMarsAudioLogPlayback();
	AudioLog.bActive = Lines.Num() > 0;
	AudioLog.Title = Title;
	AudioLog.Speaker = Speaker;
	AudioLog.Lines = Lines;
	AudioLog.Pitch = PitchHz;
	AudioLog.Line = -1;
	FString Archive = Title;
	AddLog(Archive);
	if (AMarsCharacter* Player = PlayerChar(GetWorld()))
	{
		if (UMarsAudioManager* Audio = Player->GetAudioManager())
		{
			Audio->PlayCherenkovZap(0.4f);   // transmission crackle
			Audio->PlayUIBeep(0.8f);
		}
	}
	if (Event != NAME_None)
	{
		Report(GetWorld(), Event);
	}
}

void UMarsNarrativeDirector::TickAudioLog(float DeltaTime)
{
	if (!AudioLog.bActive)
	{
		return;
	}
	AudioLog.LineTime += DeltaTime;
	AMarsCharacter* Player = PlayerChar(GetWorld());
	UAriaVoiceComponent* Voice = Player ? Player->GetAriaVoice() : nullptr;
	if (AudioLog.Line >= 0)
	{
		// Next line once this one has been spoken; with the voice off, a reading-speed timer.
		const bool bVoiceOn = Voice && FMarsUserSettings::Get().AriaVoiceStyle != 3;
		const float MinTime = bVoiceOn ? AudioLog.LineDuration * 0.6f : AudioLog.LineDuration;
		const bool bStillTalking = bVoiceOn && Voice->IsPlayingOrRendering() && AudioLog.LineTime < AudioLog.LineDuration * 3.0f;
		if (AudioLog.LineTime < MinTime || bStillTalking)
		{
			return;
		}
	}
	++AudioLog.Line;
	if (!AudioLog.Lines.IsValidIndex(AudioLog.Line))
	{
		AudioLog.bActive = false;
		return;
	}
	const FString& L = AudioLog.Lines[AudioLog.Line];
	AudioLog.LineTime = 0.0f;
	AudioLog.LineDuration = 2.2f + L.Len() * 0.055f;
	if (Voice)
	{
		Voice->SpeakAs(L, AudioLog.Pitch);
	}
	if (Player && Player->GetAudioManager() && FMath::FRand() < 0.5f)
	{
		Player->GetAudioManager()->PlayCherenkovZap(0.2f);
	}
}

// ----------------------------------------------------------------------------
// Tick
// ----------------------------------------------------------------------------

void UMarsNarrativeDirector::Tick(float DeltaTime)
{
	UWorld* World = GetWorld();
	if (!World || World->IsPaused())
	{
		return;
	}
	ObjectiveFlash = FMath::Max(ObjectiveFlash - DeltaTime * 0.4f, 0.0f);
	TickAudioLog(DeltaTime);

	if (bFreeRoam)
	{
		TickFreeRoam(DeltaTime);
	}
	else if (Steps.IsValidIndex(StepIndex))
	{
		const FMarsStoryStep& S = Steps[StepIndex];
		const bool bPrior = S.bAcceptPriorEvent && S.Event != NAME_None && FiredEvents.Contains(S.Event);
		if (bPrior || (S.Poll && S.Poll(World)))
		{
			Advance();
		}
	}

	// Story-driven dust squall (does not fight a solar storm for control of the weather).
	if (SquallRemaining > 0.0f)
	{
		SquallRemaining -= DeltaTime;
		const UMarsSolarStormManager* Solar = UMarsSolarStormManager::Get(this);
		if (UMarsEnvironmentSubsystem* SqEnv = World->GetSubsystem<UMarsEnvironmentSubsystem>(); SqEnv && !(Solar && Solar->IsThreat()))
		{
			SqEnv->SetForcedStorm(SquallRemaining > 0.0f ? 0.65f : -1.0f);
			bSquallActive = SquallRemaining > 0.0f;
		}
	}

	TargetRefresh -= DeltaTime;
	if (TargetRefresh <= 0.0f)
	{
		TargetRefresh = 1.0f;
		RefreshTarget();
	}

	// Escalation: the deeper into the campaign, the more the symptoms bite.
	const EMarsChapter Chapter = GetChapter();
	switch (Chapter)
	{
	case EMarsChapter::Isolation:     Escalation = GetStorySol() >= 3 ? 0.12f : 0.0f; break;
	case EMarsChapter::Contamination: Escalation = 0.3f + 0.04f * FMath::Max(GetStorySol() - 4, 0); break;
	case EMarsChapter::Collapse:      Escalation = 0.55f + 0.05f * FMath::Max(GetStorySol() - 8, 0); break;
	case EMarsChapter::Climax:        Escalation = 0.85f; break;
	default:                          Escalation = 0.45f; break;
	}
	if (AMarsCharacter* Player = PlayerChar(World))
	{
		if (UPlayerBiometricsComponent* Bio = Player->GetBiometrics())
		{
			Bio->NarrativeEscalation = Escalation;
			// Act III onwards the bio-agent progresses on its own (about +1 % load per game hour).
			if ((Chapter == EMarsChapter::Collapse || Chapter == EMarsChapter::Climax) && !Bio->IsDead())
			{
				Bio->ExtremophileBioLoad = FMath::Min(Bio->ExtremophileBioLoad + MarsTime::ToGameHours(this, DeltaTime) * 0.01f, 1.0f);
			}
		}
	}

	// Weather follows the story: a calm start, storm season from Act III.
	if (UMarsEnvironmentSubsystem* MutableEnv = World->GetSubsystem<UMarsEnvironmentSubsystem>())
	{
		const int32 Sol = MutableEnv->GetSolNumber();
		MutableEnv->StormChancePerHour = Chapter == EMarsChapter::Isolation ? (Sol <= 1 ? 0.0f : 0.015f) : Chapter == EMarsChapter::Contamination ? 0.04f : 0.1f;
		MutableEnv->SpeChancePerStormHour = (Chapter == EMarsChapter::Collapse || Chapter == EMarsChapter::Climax) ? 0.2f : 0.05f;
	}
}
