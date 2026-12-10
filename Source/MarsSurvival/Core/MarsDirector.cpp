#include "Core/MarsDirector.h"

#include "MarsSurvival.h"
#include "AI/AriaSubsystem.h"
#include "Audio/MarsAudioManager.h"
#include "Base/MarsBaseModule.h"
#include "Core/MarsNarrativeDirector.h"
#include "Core/MarsTutorialManager.h"
#include "Hallucination/HallucinationDirectorComponent.h"
#include "Items/MarsItemLibrary.h"
#include "Items/MarsPickup.h"
#include "Player/MarsCharacter.h"
#include "Player/PlayerBiometricsComponent.h"
#include "Stations/MarsStoryStations.h"
#include "World/MarsCargoCrate.h"
#include "World/MarsStationSubsystem.h"
#include "World/MarsVentHatch.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"

namespace
{
	FString PickLine(std::initializer_list<const TCHAR*> Lines)
	{
		const int32 N = static_cast<int32>(Lines.size());
		return *(Lines.begin() + FMath::RandRange(0, N - 1));
	}

	/** "[SEC-05] MED-BAY" -> "Med-Bay": how A.R.I.A. says a room out loud. Her own core is "my core". */
	FString SpokenName(const AMarsBaseModule* M)
	{
		if (!M)
		{
			return TEXT("that room");
		}
		if (M->ModuleType == EMarsModuleType::AriaCore)
		{
			return TEXT("my core");
		}
		FString Name = M->GetModuleName();
		int32 Close = INDEX_NONE;
		if (Name.StartsWith(TEXT("[")) && Name.FindChar(TEXT(']'), Close))
		{
			Name = Name.Mid(Close + 1).TrimStartAndEnd();
		}
		Name = Name.Replace(TEXT("&"), TEXT("and"));
		TArray<FString> Words;
		Name.ParseIntoArray(Words, TEXT(" "));
		for (FString& W : Words)
		{
			if (W.Contains(TEXT(".")) || W == TEXT("and") || W == TEXT("EVA") || W == TEXT("CCTV") || W == TEXT("RTG") || W == TEXT("CO2") || W == TEXT("O2"))
			{
				continue; // initialisms stay as they are
			}
			W = W.ToLower();
			for (int32 i = 0; i < W.Len(); ++i)
			{
				if (i == 0 || W[i - 1] == TEXT('-'))
				{
					W[i] = FChar::ToUpper(W[i]);
				}
			}
		}
		return TEXT("the ") + FString::Join(Words, TEXT(" "));
	}

	/** Rooms where you actually spend time (corridors, the stairwell and the airlock are only passed through). */
	bool IsRoom(const AMarsBaseModule* M)
	{
		return M && M->ModuleType != EMarsModuleType::RingCorridor && M->ModuleType != EMarsModuleType::Stairwell
			&& M->ModuleType != EMarsModuleType::AirlockDecon;
	}
}

UMarsDirector* UMarsDirector::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UMarsDirector>() : nullptr;
}

bool UMarsDirector::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

const TCHAR* UMarsDirector::KindName(EDisturb Kind)
{
	switch (Kind)
	{
	case EDisturb::PowerReroute:   return TEXT("power reroute");
	case EDisturb::LightStutter:   return TEXT("light stutter");
	case EDisturb::SafeRoomSounds: return TEXT("sounds in the room");
	case EDisturb::EquipmentShift: return TEXT("equipment shift");
	case EDisturb::HatchJam:       return TEXT("hatch jam");
	default:                       return TEXT("?");
	}
}

AMarsCharacter* UMarsDirector::FindCrew() const
{
	// Driving, the pawn is the rover: the base is not where you are, so nothing happens to it.
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	return PC ? Cast<AMarsCharacter>(PC->GetPawn()) : nullptr;
}

float UMarsDirector::CampaignEscalation() const
{
	const UMarsNarrativeDirector* Story = UMarsNarrativeDirector::Get(this);
	return Story && Story->IsStarted() ? Story->GetEscalation() : 0.0f;
}

AMarsBaseModule* UMarsDirector::GetComfortModule() const
{
	AMarsBaseModule* Best = nullptr;
	float BestSeconds = 60.0f; // a room becomes "yours" after a minute or so of settled time
	for (const TPair<TWeakObjectPtr<AMarsBaseModule>, float>& Pair : Dwell)
	{
		if (Pair.Value > BestSeconds && Pair.Key.IsValid())
		{
			Best = Pair.Key.Get();
			BestSeconds = Pair.Value;
		}
	}
	return Best;
}

bool UMarsDirector::IsQuietTime(const AMarsCharacter* C) const
{
	// Settled: calm, nothing has shown itself for a minute, and the base itself has kept still.
	const UPlayerBiometricsComponent* Bio = C->GetBiometrics();
	const UHallucinationDirectorComponent* Halluc = C->GetHallucinationDirector();
	return Bio && Bio->PanicLevel < 0.3f && (!Halluc || !Halluc->HasRecentPhantom(60.0f))
		&& GetWorld()->GetTimeSeconds() - LastDisturbanceTime > 60.0;
}

void UMarsDirector::UpdateComfort(AMarsCharacter* C, float Step)
{
	// Time spent per room, fading over a quarter of an hour: the director knows your habits, not your history.
	const float Decay = FMath::Exp(-Step / 900.0f);
	for (auto It = Dwell.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid())
		{
			It.RemoveCurrent();
			continue;
		}
		It.Value() *= Decay;
	}
	AMarsBaseModule* Here = C ? C->GetCurrentModule() : nullptr;
	if (!Here)
	{
		Comfort = FMath::Max(Comfort - Step / 600.0f, 0.0f); // out there, the base waits for you to come back
		return;
	}
	if (IsRoom(Here))
	{
		Dwell.FindOrAdd(Here) += Step;
	}
	if (IsQuietTime(C))
	{
		const bool bHome = Here == GetComfortModule();
		Comfort = FMath::Min(Comfort + Step / 240.0f * (bHome ? 1.6f : 1.0f), 1.0f);
	}
	else
	{
		Comfort = FMath::Max(Comfort - Step / 60.0f, 0.0f);
	}
}

void UMarsDirector::ScheduleNext(float Escalation)
{
	// Sol 2: every seven minutes or so of indoor time; by the climax, every two. Never a rhythm to learn.
	const float E01 = FMath::Clamp(Escalation / 0.85f, 0.0f, 1.0f);
	NextTimer = FMath::Lerp(420.0f, 120.0f, E01) * FMath::FRandRange(0.6f, 1.4f);
}

void UMarsDirector::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld())
	{
		return;
	}
	Shock = FMath::Max(Shock - DeltaTime / 75.0f, 0.0f);
	SampleTimer -= DeltaTime;
	if (SampleTimer > 0.0f)
	{
		return;
	}
	const float Step = 0.5f;
	SampleTimer = Step;

	AMarsCharacter* C = FindCrew();
	UpdateComfort(C, Step);

	const UMarsNarrativeDirector* Story = UMarsNarrativeDirector::Get(this);
	const AMarsTutorialManager* Tutorial = AMarsTutorialManager::Get(this);
	const UPlayerBiometricsComponent* Bio = C ? C->GetBiometrics() : nullptr;
	const bool bActive = Bio && !Bio->IsDead() && !C->IsSleeping() && Story && Story->IsStarted() && !(Tutorial && Tutorial->IsActive());
	const float E = CampaignEscalation();

	// Quiet early Sols stay quiet (E = 0): comfort and shocks only start to count once the story has turned.
	const float Gate = FMath::Clamp(E / 0.3f, 0.0f, 1.0f);
	Tension = bActive ? FMath::Clamp(E * 0.4f + Gate * (Comfort * 0.3f + Shock * 0.35f), 0.0f, 1.0f) : 0.0f;

	if (!bActive || Story->GetStorySol() < 2 || !C->GetCurrentModule())
	{
		return; // the clock only runs while you are indoors and awake, from Sol 2
	}
	if (!bScheduled)
	{
		bScheduled = true;
		ScheduleNext(E);
	}
	// The more settled you are, the sooner it comes.
	NextTimer -= Step * (0.6f + 0.9f * Comfort);
	if (NextTimer > 0.0f)
	{
		return;
	}
	const UHallucinationDirectorComponent* Halluc = C->GetHallucinationDirector();
	if (Halluc && Halluc->HasRecentPhantom(20.0f))
	{
		NextTimer = 20.0f; // one thing at a time
		return;
	}
	if (PickAndDisturb(C, E))
	{
		ScheduleNext(E);
	}
	else
	{
		NextTimer = 25.0f; // nothing fitted here: try again soon, somewhere else
	}
}

bool UMarsDirector::PickAndDisturb(AMarsCharacter* C, float Escalation)
{
	// Weighted by context; the last two kinds are mostly excluded, so it never settles into a pattern.
	TArray<TPair<EDisturb, float>> Options;
	Options.Add({ EDisturb::LightStutter, 2.0f });
	Options.Add({ EDisturb::EquipmentShift, 1.2f });
	if (Escalation > 0.0f)
	{
		Options.Add({ EDisturb::PowerReroute, 2.0f + 2.0f * Comfort });
		Options.Add({ EDisturb::SafeRoomSounds, 1.5f + 1.5f * Comfort });
		Options.Add({ EDisturb::HatchJam, 0.8f });
	}
	auto Weight = [this, &Options](int32 i)
	{
		return Recent.Contains(static_cast<uint8>(Options[i].Key)) && Options.Num() > 1 ? Options[i].Value * 0.15f : Options[i].Value;
	};
	while (Options.Num() > 0)
	{
		float Total = 0.0f;
		for (int32 i = 0; i < Options.Num(); ++i)
		{
			Total += Weight(i);
		}
		float Roll = FMath::FRand() * Total;
		int32 Pick = Options.Num() - 1;
		for (int32 i = 0; i < Options.Num(); ++i)
		{
			if (Roll <= Weight(i))
			{
				Pick = i;
				break;
			}
			Roll -= Weight(i);
		}
		if (Disturb(C, Options[Pick].Key, Escalation))
		{
			return true;
		}
		Options.RemoveAt(Pick);
	}
	return false;
}

bool UMarsDirector::Disturb(AMarsCharacter* C, EDisturb Kind, float Escalation)
{
	if (!C)
	{
		return false;
	}
	bool bDone = false;
	Pending = FRecord();
	Pending.Kind = Kind;
	switch (Kind)
	{
	case EDisturb::PowerReroute:   bDone = DoPowerReroute(C, Escalation); break;
	case EDisturb::LightStutter:   bDone = DoLightStutter(C); break;
	case EDisturb::SafeRoomSounds: bDone = DoSafeRoomSounds(C); break;
	case EDisturb::EquipmentShift: bDone = DoEquipmentShift(C); break;
	case EDisturb::HatchJam:       bDone = DoHatchJam(C, Escalation); break;
	default: break;
	}
	if (!bDone)
	{
		return false;
	}
	Recent.Insert(static_cast<uint8>(Kind), 0);
	Recent.SetNum(FMath::Min(Recent.Num(), 2));
	LastDisturbanceTime = GetWorld()->GetTimeSeconds();
	Pending.Time = LastDisturbanceTime;
	History.Insert(Pending, 0);
	History.SetNum(FMath::Min(History.Num(), 8));
	// The settled feeling breaks; the jolt lingers and feeds the hallucination director for a minute or so.
	Comfort *= 0.4f;
	Shock = FMath::Max(Shock, Kind == EDisturb::PowerReroute || Kind == EDisturb::SafeRoomSounds ? 1.0f : 0.5f);
	UE_LOG(LogMarsSurvival, Log, TEXT("MarsDirector: %s (escalation %.2f, comfort %.2f, tension %.2f)"), *LastDisturbance, Escalation, Comfort, Tension);
	return true;
}

bool UMarsDirector::DoPowerReroute(AMarsCharacter* C, float Escalation)
{
	// The room you are in - the one you trust most if you are in it. Never somewhere already dark or venting.
	AMarsBaseModule* Target = C->GetCurrentModule();
	if (!Target || Target->IsBlackedOut() || Target->IsBreached() || Target->IsDecompressing() || Target->ModuleType == EMarsModuleType::AirlockDecon)
	{
		return false;
	}
	const float Seconds = FMath::Lerp(45.0f, 110.0f, FMath::Clamp(Escalation / 0.85f, 0.0f, 1.0f)) * FMath::FRandRange(0.8f, 1.2f);
	Target->SetBlackout(Seconds);
	if (UMarsAudioManager* Audio = C->GetAudioManager())
	{
		Audio->PlayCherenkovZap(0.25f); // the breaker
	}
	const FString Room = SpokenName(Target);
	// Later in the campaign it is not always A.R.I.A. doing it, and she says so.
	const bool bUnexplained = Escalation >= 0.3f && FMath::FRand() < 0.5f;
	FString Line = bUnexplained
		? PickLine({
			TEXT("That wasn't me. The grid just dropped {room}, and I didn't tell it to."),
			TEXT("My board says the lights in {room} are on. Full power. Are they?"),
			TEXT("I didn't reroute anything. Something pulled {room} off the grid. From the inside.") })
		: PickLine({
			TEXT("Sorry, that's me. I'm shedding {room} for a minute. The scrubbers need the power more than your lights do."),
			TEXT("Load spike on the grid. I've dropped {room} to emergency lighting. Give me a minute or two."),
			TEXT("I'm rerouting around a fault, so {room} goes dark for a bit. Stay put or move on, your call.") });
	Say(Line.Replace(TEXT("{room}"), *Room));
	LastDisturbance = FString::Printf(TEXT("%s in %s%s"), KindName(EDisturb::PowerReroute), *Target->GetModuleName(), bUnexplained ? TEXT(" (unexplained)") : TEXT(""));
	Pending.Room = Room;
	Pending.bUnexplained = bUnexplained;
	return true;
}

bool UMarsDirector::DoLightStutter(AMarsCharacter* C)
{
	// The room ahead of you stutters (or the one you stand in). No reason is ever given.
	const UMarsStationSubsystem* Station = GetWorld()->GetSubsystem<UMarsStationSubsystem>();
	AMarsBaseModule* Here = C->GetCurrentModule();
	if (!Station || !Here)
	{
		return false;
	}
	const FVector Eye = C->GetActorLocation();
	const FVector Fwd = C->GetControlRotation().Vector().GetSafeNormal2D();
	AMarsBaseModule* Target = nullptr;
	float Best = 2600.0f;
	for (AMarsBaseModule* M : Station->GetModules())
	{
		if (!M || M == Here || M->IsBlackedOut() || FMath::Abs(M->GetActorLocation().Z - Here->GetActorLocation().Z) > 200.0f)
		{
			continue; // same deck only
		}
		const FVector To = M->GetActorLocation() - Eye;
		const float D = To.Size2D();
		if (D < Best && FVector::DotProduct(To.GetSafeNormal2D(), Fwd) > 0.4f)
		{
			Best = D;
			Target = M;
		}
	}
	if (!Target)
	{
		Target = Here;
	}
	if (!Target || Target->IsBlackedOut())
	{
		return false;
	}
	Target->ForceFlicker(FMath::FRandRange(2.5f, 5.0f));
	LastDisturbance = FString::Printf(TEXT("%s in %s"), KindName(EDisturb::LightStutter), *Target->GetModuleName());
	Pending.Room = SpokenName(Target);
	return true;
}

bool UMarsDirector::DoSafeRoomSounds(AMarsCharacter* C)
{
	AMarsBaseModule* Here = C->GetCurrentModule();
	UMarsAudioManager* Audio = C->GetAudioManager();
	const UMarsStationSubsystem* Station = GetWorld()->GetSubsystem<UMarsStationSubsystem>();
	if (!Here || !Audio || !Station || !IsRoom(Here))
	{
		return false;
	}
	const FVector P = C->GetActorLocation();
	// Is there a room right over your head? Then it walks up there.
	bool bUpstairs = false;
	for (const AMarsBaseModule* M : Station->GetModules())
	{
		if (M && M != Here && M->IsPointInside(P + FVector(0.0f, 0.0f, 450.0f), 0.0f))
		{
			bUpstairs = true;
			break;
		}
	}
	EPhantomType Type = EPhantomType::HullKnocking;
	FVector Where;
	const FTransform T = Here->GetActorTransform();
	const FVector Local = T.InverseTransformPosition(P);
	if (bUpstairs && FMath::RandBool())
	{
		Type = EPhantomType::Footsteps;
		Where = P + C->GetActorForwardVector() * FMath::FRandRange(-250.0f, 250.0f) + FVector(0.0f, 0.0f, Here->RoomSize.Z + 80.0f);
	}
	else if (FMath::RandBool())
	{
		// Knocking from inside the side wall furthest from you.
		Type = EPhantomType::HullKnocking;
		const float Side = Local.Y > 0.0f ? -1.0f : 1.0f;
		Where = T.TransformPosition(FVector(FMath::Clamp(Local.X + FMath::FRandRange(-200.0f, 200.0f), -Here->RoomSize.X * 0.4f, Here->RoomSize.X * 0.4f),
			Side * (Here->RoomSize.Y * 0.5f + 15.0f), 120.0f));
	}
	else
	{
		// Scraping behind the end bulkhead you are facing away from.
		Type = EPhantomType::MetalScraping;
		const float End = Local.X > 0.0f ? -1.0f : 1.0f;
		Where = T.TransformPosition(FVector(End * (Here->RoomSize.X * 0.5f + 15.0f), FMath::FRandRange(-100.0f, 100.0f), 90.0f));
	}
	Audio->PlayPhantom(Type, Where, 0.55f);
	if (UPlayerBiometricsComponent* Bio = C->GetBiometrics())
	{
		Bio->NotifyStartle(0.05f);
	}
	Pending.Detail = Type == EPhantomType::Footsteps ? TEXT("footsteps above") : Type == EPhantomType::HullKnocking ? TEXT("knocking in the wall") : TEXT("scraping behind the bulkhead");
	Pending.Room = SpokenName(Here);
	LastDisturbance = FString::Printf(TEXT("%s (%s) in %s"), KindName(EDisturb::SafeRoomSounds), *Pending.Detail, *Here->GetModuleName());
	return true;
}

bool UMarsDirector::DoEquipmentShift(AMarsCharacter* C)
{
	// Something in a room you are NOT in moves to another spot in that room while nobody watches.
	UWorld* World = GetWorld();
	const UMarsStationSubsystem* Station = World->GetSubsystem<UMarsStationSubsystem>();
	if (!Station)
	{
		return false;
	}
	// Loose things: pickups, and any sample crate you set down (X) and walked away from.
	const AMarsBaseModule* Home = GetComfortModule();
	TArray<TPair<AActor*, AMarsBaseModule*>> Candidates;
	auto Consider = [&](AActor* Thing)
	{
		if (!IsValid(Thing) || Thing->IsHidden() || Thing->GetAttachParentActor())
		{
			return;
		}
		const FVector L = Thing->GetActorLocation();
		AMarsBaseModule* M = Station->FindModuleContainingPoint(L);
		if (!IsRoom(M) || M == C->GetCurrentModule() || FVector::Dist(L, C->GetActorLocation()) < 900.0f || CanSee(C, L))
		{
			return;
		}
		Candidates.Add({ Thing, M });
		if (M == Home)
		{
			Candidates.Add({ Thing, M }); // things in your own room are twice as likely to wander
		}
	};
	for (TActorIterator<AMarsPickup> It(World); It; ++It)
	{
		Consider(*It);
	}
	for (TActorIterator<AMarsCargoCrate> It(World); It; ++It)
	{
		if (!It->bHeldView)
		{
			Consider(*It);
		}
	}
	FCollisionQueryParams Q(SCENE_QUERY_STAT(MarsDirectorShift), false);
	Q.AddIgnoredActor(C);
	for (int32 Attempt = 0; Attempt < 4 && Candidates.Num() > 0; ++Attempt)
	{
		const int32 Index = FMath::RandRange(0, Candidates.Num() - 1);
		AActor* Pickup = Candidates[Index].Key;
		AMarsBaseModule* M = Candidates[Index].Value;
		Candidates.RemoveAt(Index);
		Q.ClearIgnoredActors();
		Q.AddIgnoredActor(C);
		Q.AddIgnoredActor(Pickup);
		// How high it rides over whatever it was resting on.
		FHitResult Below;
		const FVector Old = Pickup->GetActorLocation();
		const float Rest = World->LineTraceSingleByChannel(Below, Old, Old - FVector(0, 0, 200.0f), ECC_Visibility, Q)
			? FMath::Clamp(Old.Z - Below.ImpactPoint.Z, 0.0f, 40.0f) : 10.0f;
		const FTransform T = M->GetActorTransform();
		const float FloorZ = M->GetActorLocation().Z;
		for (int32 Try = 0; Try < 14; ++Try)
		{
			const FVector Top = T.TransformPosition(FVector(FMath::FRandRange(-0.38f, 0.38f) * M->RoomSize.X, FMath::FRandRange(-0.3f, 0.3f) * M->RoomSize.Y, 150.0f));
			FHitResult Floor;
			if (!World->LineTraceSingleByChannel(Floor, Top, Top - FVector(0, 0, 300.0f), ECC_Visibility, Q)
				|| Floor.ImpactNormal.Z < 0.9f || FMath::Abs(Floor.ImpactPoint.Z - FloorZ) > 12.0f)
			{
				continue; // only the open deck: not on top of furniture, not into a stair well
			}
			const FVector Spot = Floor.ImpactPoint + FVector(0, 0, Rest);
			if (FVector::Dist(Spot, Old) < 150.0f || CanSee(C, Spot)
				|| World->OverlapAnyTestByChannel(Floor.ImpactPoint + FVector(0, 0, 40.0f), FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(32.0f), Q))
			{
				continue;
			}
			Pickup->SetActorLocation(Spot);
			const AMarsCargoCrate* Crate = Cast<AMarsCargoCrate>(Pickup);
			const AMarsPickup* Item = Cast<AMarsPickup>(Pickup);
			const FString What = Crate ? AMarsCargoCrate::SampleName(Crate->ItemType) + TEXT(" crate") : Item ? UMarsItemLibrary::GetItemName(Item->ItemType).ToString() : Pickup->GetName();
			LastDisturbance = FString::Printf(TEXT("%s (%s) in %s"), KindName(EDisturb::EquipmentShift), *What, *M->GetModuleName());
			Pending.Room = SpokenName(M);
			Pending.Detail = What.ToLower();
			return true;
		}
	}
	// Nothing loose to move: a locker you emptied and left hanging open is shut again when you come back.
	TArray<TPair<AMarsStorageLocker*, AMarsBaseModule*>> Lockers;
	for (TActorIterator<AMarsStorageLocker> It(World); It; ++It)
	{
		const FVector L = It->GetActorLocation() + It->GetActorForwardVector() * 40.0f + FVector(0.0f, 0.0f, 100.0f);
		AMarsBaseModule* M = Station->FindModuleContainingPoint(L);
		if (It->AreDoorsOpen() && IsRoom(M) && M != C->GetCurrentModule() && FVector::Dist(L, C->GetActorLocation()) >= 900.0f && !CanSee(C, L))
		{
			Lockers.Add({ *It, M });
		}
	}
	if (Lockers.Num() > 0)
	{
		const TPair<AMarsStorageLocker*, AMarsBaseModule*>& Pick = Lockers[FMath::RandRange(0, Lockers.Num() - 1)];
		Pick.Key->ShutByBase();
		// "CREW LOCKER (EVACUATED)" -> "crew locker", "RATIONS" -> "rations locker", "EVA SUPPLY" -> "EVA supply locker".
		FString What = Pick.Key->StationName;
		int32 Paren = INDEX_NONE;
		if (What.FindChar(TEXT('('), Paren))
		{
			What = What.Left(Paren).TrimEnd();
		}
		What = What.ToLower().Replace(TEXT("eva "), TEXT("EVA ")).Replace(TEXT("okafor"), TEXT("Okafor"));
		if (!What.Contains(TEXT("locker")) && !What.Contains(TEXT("cabinet")) && !What.Contains(TEXT("rack")))
		{
			What += TEXT(" locker");
		}
		LastDisturbance = FString::Printf(TEXT("%s (%s shut) in %s"), KindName(EDisturb::EquipmentShift), *What, *Pick.Value->GetModuleName());
		Pending.Room = SpokenName(Pick.Value);
		Pending.Detail = What;
		return true;
	}
	return false;
}

bool UMarsDirector::DoHatchJam(AMarsCharacter* C, float Escalation)
{
	// A hatch you will meet later (never one you are standing at) seizes: the routine way round is gone for now.
	// The manual release always works, so it can never lock you in or out of anything.
	// Hatches sit in the wall, so the room they serve is found a step to either side of the panel.
	const UMarsStationSubsystem* Station = GetWorld()->GetSubsystem<UMarsStationSubsystem>();
	auto RoomOf = [Station](const AMarsVentHatch* H) -> const AMarsBaseModule*
	{
		if (!Station)
		{
			return nullptr;
		}
		const FVector L = H->GetActorLocation();
		const FVector F = H->GetActorForwardVector() * 120.0f;
		for (const FVector& P : { L, L + F, L - F })
		{
			if (const AMarsBaseModule* M = Station->FindModuleContainingPoint(P))
			{
				if (IsRoom(M))
				{
					return M;
				}
			}
		}
		return nullptr;
	};
	TArray<TPair<AMarsVentHatch*, const AMarsBaseModule*>> Candidates;
	for (TActorIterator<AMarsVentHatch> It(GetWorld()); It; ++It)
	{
		const float D = FVector::Dist(It->GetActorLocation(), C->GetActorLocation());
		if (It->GetFault() == EMarsVentFault::None && D > 1500.0f && D < 6000.0f)
		{
			if (const AMarsBaseModule* Room = RoomOf(*It))
			{
				Candidates.Add({ *It, Room });
			}
		}
	}
	if (Candidates.Num() == 0)
	{
		return false;
	}
	const TPair<AMarsVentHatch*, const AMarsBaseModule*>& Pick = Candidates[FMath::RandRange(0, Candidates.Num() - 1)];
	AMarsVentHatch* Hatch = Pick.Key;
	const AMarsBaseModule* M = Pick.Value;
	Hatch->SetFault(EMarsVentFault::Jammed);
	FString Line = Escalation >= 0.3f && FMath::RandBool()
		? PickLine({
			TEXT("A vent hatch just seized in {room}. Nothing on my side did that. Nobody's in the duct. I checked."),
			TEXT("Hatch actuator by {room} faulted. Again. Something keeps leaning on it.") })
		: PickLine({
			TEXT("Heads up, the vent hatch in {room} just jammed. Manual release, when you get there."),
			TEXT("Hatch actuator in {room} seized. Dust, probably. You'll have to work it free, or go round.") });
	Line = Line.Replace(TEXT("{room}"), *SpokenName(M));
	Say(Line);
	LastDisturbance = FString::Printf(TEXT("%s in %s"), KindName(EDisturb::HatchJam), M ? *M->GetModuleName() : TEXT("a duct"));
	Pending.Room = SpokenName(M);
	return true;
}

void UMarsDirector::Say(const FString& Line) const
{
	if (UAriaSubsystem* Aria = GetWorld()->GetSubsystem<UAriaSubsystem>())
	{
		Aria->SayScripted(Line);
	}
}

bool UMarsDirector::CanSee(const AMarsCharacter* C, const FVector& Where) const
{
	const UCameraComponent* Cam = C->GetFirstPersonCamera();
	const FVector Eye = Cam ? Cam->GetComponentLocation() : C->GetActorLocation() + FVector(0.0f, 0.0f, 60.0f);
	const FVector To = Where - Eye;
	if (FVector::DotProduct(To.GetSafeNormal(), C->GetControlRotation().Vector()) < 0.35f)
	{
		return false; // well outside the view cone
	}
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(MarsDirectorSee), false, C);
	return !GetWorld()->LineTraceSingleByChannel(Hit, Eye, Where, ECC_Visibility, Q) || FVector::Dist(Hit.ImpactPoint, Where) < 40.0f;
}

bool UMarsDirector::DevDisturb(int32 Kind)
{
	AMarsCharacter* C = FindCrew();
	const float E = FMath::Max(CampaignEscalation(), 0.3f);
	const bool bDone = Kind < 0 ? PickAndDisturb(C, E)
		: Disturb(C, static_cast<EDisturb>(FMath::Clamp(Kind, 0, static_cast<int32>(EDisturb::Count) - 1)), E);
	if (!bDone)
	{
		UE_LOG(LogMarsSurvival, Log, TEXT("MarsDirector: dev disturbance %d did not fit here"), Kind);
	}
	return bDone;
}

FString UMarsDirector::DescribeState() const
{
	const AMarsBaseModule* Home = GetComfortModule();
	return FString::Printf(TEXT("escalation %.2f comfort %.2f shock %.2f tension %.2f next %.0f s home %s last '%s'"),
		CampaignEscalation(), Comfort, Shock, Tension, NextTimer, Home ? *Home->GetModuleName() : TEXT("-"), *LastDisturbance);
}
