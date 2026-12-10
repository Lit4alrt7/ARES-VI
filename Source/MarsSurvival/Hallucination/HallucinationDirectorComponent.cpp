#include "Hallucination/HallucinationDirectorComponent.h"
#include "Player/EVASuitComponent.h"
#include "World/MarsBulkheadDoor.h"
#include "Player/PlayerBiometricsComponent.h"

#include "Audio/MarsAudioManager.h"
#include "Base/MarsBaseModule.h"
#include "Hallucination/MarsPhantomActor.h"
#include "Hallucination/HallucinationPhantom.h"
#include "EngineUtils.h"
#include "Player/MarsCharacter.h"
#include "Rendering/RetroPostProcessComponent.h"
#include "Camera/CameraComponent.h"
#include "Core/MarsNarrativeDirector.h"
#include "Vehicles/MarsTrackedRover.h"
#include "AI/AriaSubsystem.h"
#include "Stations/MarsCctvBank.h"
#include "World/MarsRadiationSystem.h"
#include "Core/MarsDirector.h"
#include "World/MarsWreck.h"
#include "Engine/World.h"

UHallucinationDirectorComponent::UHallucinationDirectorComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PhantomClass = AMarsPhantomActor::StaticClass();
}

void UHallucinationDirectorComponent::BeginPlay()
{
	Super::BeginPlay();
	if (const AMarsCharacter* Character = Cast<AMarsCharacter>(GetOwner()))
	{
		if (UPlayerBiometricsComponent* Bio = Character->GetBiometrics())
		{
			Bio->OnPhantomTriggered.AddDynamic(this, &UHallucinationDirectorComponent::HandlePhantom);
			Bio->OnCherenkovFlash.AddDynamic(this, &UHallucinationDirectorComponent::HandleCherenkovFlash);
		}
	}
}

void UHallucinationDirectorComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	UpdateStructuralGroans(DeltaTime);
	UpdatePeekers(DeltaTime);
	UpdateHorrorAmbience(DeltaTime);
	UpdateEncounters(DeltaTime);
}

// ----------------------------------------------------------------------------
// Guaranteed encounters
// ----------------------------------------------------------------------------

void UHallucinationDirectorComponent::UpdateEncounters(float DeltaTime)
{
	AMarsCharacter* C = Cast<AMarsCharacter>(GetOwner());
	UPlayerBiometricsComponent* Bio = C ? C->GetBiometrics() : nullptr;
	if (!Bio || Bio->IsDead() || C->IsSleeping())
	{
		return;
	}
	bool bInWreck = false;
	const float Threat = ComputeThreat(bInWreck);
	LastThreat = Threat;
	UpdateKnocks(DeltaTime);
	UMarsNarrativeDirector* Story = UMarsNarrativeDirector::Get(this);
	const bool bForced = Story && Story->ConsumeForcedEncounter();
	if (bForced)
	{
		EncounterTimer = 0.0f;
	}
	else if (Threat < 0.3f)
	{
		EncounterTimer = FMath::Max(EncounterTimer, 30.0f);
		// Below the encounter threshold it still shows itself now and then, at a distance: a figure at a
		// doorway, something on a camera, footsteps - never on Sol 1, never while the story is quiet.
		GlimpseTimer -= DeltaTime;
		if (Threat >= 0.15f && GlimpseTimer <= 0.0f)
		{
			GlimpseTimer = FMath::FRandRange(160.0f, 340.0f);
			if (!TryManifest(FMath::RandBool() ? EManifest::CornerPeek : EManifest::CctvIntrusion, Threat))
			{
				PlayAudioPhantom(EPhantomType::Footsteps, 0.5f);
			}
		}
		return;
	}
	EncounterTimer -= DeltaTime;
	if (FollowUp > 0.0f)
	{
		// A second, quicker scare right after the first (high threat only) - it is never "over" when you think.
		FollowUp -= DeltaTime;
		if (FollowUp <= 0.0f)
		{
			EncounterTimer = FMath::Min(EncounterTimer, 0.0f);
		}
	}
	if (EncounterTimer > 0.0f)
	{
		return;
	}
	// One manifestation at a time (camera ghosts do not count).
	for (TActorIterator<AHallucinationPhantom> It(GetWorld()); It; ++It)
	{
		if (!It->IsFeedGhost() && !It->IsDissolving())
		{
			EncounterTimer = 4.0f;
			return;
		}
	}
	const float T01 = FMath::Clamp((Threat - 0.3f) / 0.7f, 0.0f, 1.0f);
	// Wide jitter: no rhythm to learn. Wrecks are its home - it comes much more often there.
	EncounterTimer = FMath::Lerp(150.0f, 40.0f, T01) * FMath::FRandRange(0.5f, 1.5f) * (bInWreck ? 0.55f : 1.0f);
	FollowUp = (T01 > 0.5f && FMath::FRand() < 0.18f) ? FMath::FRandRange(8.0f, 16.0f) : -1.0f;

	// What is possible here, weighted; the last two kinds are excluded so it never settles into a pattern.
	TArray<TPair<EManifest, float>> Options;
	AMarsTrackedRover* Rover = Cast<AMarsTrackedRover>(C->GetAttachParentActor());
	if (Rover)
	{
		Options.Add({ EManifest::RoadGhost, 3.0f });
	}
	else if (bInWreck)
	{
		Options.Add({ EManifest::WreckLurker, 3.0f });
		Options.Add({ EManifest::BulkheadKnocks, 2.0f });
		Options.Add({ EManifest::Stalker, 1.5f });
	}
	else if (C->GetCurrentModule())
	{
		Options.Add({ EManifest::VentCrawler, bForced ? 4.0f : 2.0f });
		Options.Add({ EManifest::Stalker, 2.0f });
		Options.Add({ EManifest::CornerPeek, 1.5f });
		Options.Add({ EManifest::CctvIntrusion, 1.0f });
		Options.Add({ EManifest::BulkheadKnocks, 1.0f });
	}
	else
	{
		Options.Add({ EManifest::Stalker, 2.0f });
		Options.Add({ EManifest::RoverWatcher, 2.0f });
	}
	for (int32 Attempt = 0; Attempt < 6 && Options.Num() > 0; ++Attempt)
	{
		float Total = 0.0f;
		for (const TPair<EManifest, float>& O : Options)
		{
			Total += RecentManifest.Contains(static_cast<uint8>(O.Key)) && Options.Num() > 1 ? O.Value * 0.15f : O.Value;
		}
		float Roll = FMath::FRand() * Total;
		int32 Pick = 0;
		for (int32 i = 0; i < Options.Num(); ++i)
		{
			const float W = RecentManifest.Contains(static_cast<uint8>(Options[i].Key)) && Options.Num() > 1 ? Options[i].Value * 0.15f : Options[i].Value;
			if (Roll <= W)
			{
				Pick = i;
				break;
			}
			Roll -= W;
		}
		const EManifest Kind = Options[Pick].Key;
		if (TryManifest(Kind, FMath::Max(Threat, 0.45f)))
		{
			RecentManifest.Insert(static_cast<uint8>(Kind), 0);
			RecentManifest.SetNum(FMath::Min(RecentManifest.Num(), 2));
			return;
		}
		Options.RemoveAt(Pick);
	}
	if (Rover)
	{
		SpawnRoadGhost(Rover);
		return;
	}
	SpawnStalker(FMath::Max(Threat, 0.45f)); // every placement has a fallback: it always comes
}

float UHallucinationDirectorComponent::ComputeThreat(bool& bOutInWreck) const
{
	const AMarsCharacter* C = Cast<AMarsCharacter>(GetOwner());
	const UPlayerBiometricsComponent* Bio = C ? C->GetBiometrics() : nullptr;
	bOutInWreck = false;
	if (!Bio)
	{
		return 0.0f;
	}
	float Threat = FMath::Max(Bio->GetNeglect01(), Bio->NarrativeEscalation * 0.7f);
	if (const UMarsRadiationSystem* Rad = UMarsRadiationSystem::Get(this))
	{
		Threat = FMath::Max(Threat, Rad->GetStress01() * 0.8f);
	}
	Threat = FMath::Max(Threat, Bio->PanicLevel * 0.5f);
	// The base itself: a room you have settled into, or one that just went wrong around you, draws it closer.
	if (const UMarsDirector* Base = UMarsDirector::Get(this))
	{
		Threat = FMath::Max(Threat, Base->GetTension01() * 0.55f);
	}
	if (AMarsWreck::FindWreckAt(this, C->GetActorLocation()))
	{
		bOutInWreck = true;
		// Never on the quiet early Sols; out there in the dark it is always close.
		if (Bio->NarrativeEscalation > 0.0f)
		{
			Threat = FMath::Max(Threat + 0.2f, 0.42f);
		}
	}
	return FMath::Clamp(Threat, 0.0f, 1.0f);
}

bool UHallucinationDirectorComponent::DevManifest(int32 Kind)
{
	return TryManifest(static_cast<EManifest>(FMath::Clamp(Kind, 0, static_cast<int32>(EManifest::Count) - 1)), FMath::Max(LastThreat, 0.6f));
}

bool UHallucinationDirectorComponent::TryManifest(EManifest Kind, float Threat)
{
	AMarsCharacter* C = Cast<AMarsCharacter>(GetOwner());
	if (!C)
	{
		return false;
	}
	switch (Kind)
	{
	case EManifest::VentCrawler:    return C->GetCurrentModule() && SpawnVentCrawler(FMath::Max(Threat, 0.5f));
	case EManifest::Stalker:        SpawnStalker(Threat); return true;
	case EManifest::CornerPeek:     return SpawnCornerPeek(Threat);
	case EManifest::CctvIntrusion:  return SpawnCctvIntrusion(Threat);
	case EManifest::RoadGhost:
		if (AMarsTrackedRover* Rover = Cast<AMarsTrackedRover>(C->GetAttachParentActor()))
		{
			SpawnRoadGhost(Rover);
			return true;
		}
		return false;
	case EManifest::RoverWatcher:   return SpawnRoverWatcher(Threat);
	case EManifest::WreckLurker:    return SpawnWreckLurker(Threat);
	case EManifest::BulkheadKnocks: return StartBulkheadKnocks();
	default:                        return false;
	}
}

bool UHallucinationDirectorComponent::SpawnCornerPeek(float Threat)
{
	FVector Where, Lean;
	if (!FindPeekSpot(Where, Lean))
	{
		return false;
	}
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AHallucinationPhantom* Peek = GetWorld()->SpawnActor<AHallucinationPhantom>(AHallucinationPhantom::StaticClass(), Where, FRotator::ZeroRotator, P);
	if (!Peek)
	{
		return false;
	}
	Peek->InitPeeker(Cast<APawn>(GetOwner()), Threat, Lean);
	if (const AMarsCharacter* C = Cast<AMarsCharacter>(GetOwner()))
	{
		if (UMarsAudioManager* Audio = C->GetAudioManager())
		{
			Audio->PlayWetClicks(Where);
		}
	}
	Caption(TEXT("[something at the edge of the doorway]"));
	return true;
}

bool UHallucinationDirectorComponent::SpawnCctvIntrusion(float Threat)
{
	AMarsCctvBank* Bank = nullptr;
	for (TActorIterator<AMarsCctvBank> It(GetWorld()); It; ++It)
	{
		Bank = *It;
		break;
	}
	if (!Bank || Bank->GetFeedCount() == 0)
	{
		return false;
	}
	const int32 Feed = FMath::RandRange(0, Bank->GetFeedCount() - 1);
	Bank->SpawnFeedGhost(Feed);
	// Most of the time nobody tells you. Sometimes A.R.I.A. notices - and then it is gone.
	const AMarsCharacter* C = Cast<AMarsCharacter>(GetOwner());
	if (C && FVector::Dist(C->GetActorLocation(), Bank->GetActorLocation()) > 800.0f && FMath::FRand() < 0.35f + Threat * 0.3f)
	{
		if (UAriaSubsystem* Aria = GetWorld()->GetSubsystem<UAriaSubsystem>())
		{
			Aria->SayScripted(FString::Printf(TEXT("Motion flag on %s. ...And now there's nothing. I'm logging it. I'm not saying anything else about it."), *Bank->GetFeedLabel(Feed)));
		}
	}
	return true;
}

bool UHallucinationDirectorComponent::SpawnRoverWatcher(float Threat)
{
	AMarsCharacter* C = Cast<AMarsCharacter>(GetOwner());
	AMarsTrackedRover* Rover = nullptr;
	for (TActorIterator<AMarsTrackedRover> It(GetWorld()); It; ++It)
	{
		Rover = *It;
		break;
	}
	if (!C || !Rover || FVector::Dist2D(C->GetActorLocation(), Rover->GetActorLocation()) > 4000.0f)
	{
		return false;
	}
	// Standing just beyond the rover, on the far side from you, watching. Gone when you look straight at it.
	const FVector Away = (Rover->GetActorLocation() - C->GetActorLocation()).GetSafeNormal2D();
	FVector Where = Rover->GetActorLocation() + Away * FMath::FRandRange(900.0f, 1600.0f) + FVector(Away.Y, -Away.X, 0.0f) * FMath::FRandRange(-500.0f, 500.0f);
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(RoverWatcher), false, Rover);
	if (GetWorld()->LineTraceSingleByChannel(Hit, Where + FVector(0, 0, 2000.0f), Where - FVector(0, 0, 20000.0f), ECC_WorldStatic, Params))
	{
		Where = Hit.ImpactPoint;
	}
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AHallucinationPhantom* Watcher = GetWorld()->SpawnActor<AHallucinationPhantom>(AHallucinationPhantom::StaticClass(), Where, FRotator::ZeroRotator, P);
	if (!Watcher)
	{
		return false;
	}
	Watcher->InitPeeker(C, Threat, -Away);
	if (UMarsAudioManager* Audio = C->GetAudioManager())
	{
		Audio->PlayPhantom(EPhantomType::HullKnocking, Rover->GetActorLocation(), 0.7f);
	}
	Caption(TEXT("[knocking on the rover's hull]"));
	return true;
}

bool UHallucinationDirectorComponent::SpawnWreckLurker(float Threat)
{
	AMarsCharacter* C = Cast<AMarsCharacter>(GetOwner());
	const AMarsWreck* Wreck = C ? AMarsWreck::FindWreckAt(this, C->GetActorLocation()) : nullptr;
	if (!Wreck || !C->GetFirstPersonCamera())
	{
		return false;
	}
	TArray<FVector> Points;
	Wreck->GetHauntPoints(Points);
	const FVector Eye = C->GetFirstPersonCamera()->GetComponentLocation();
	const FVector Fwd = C->GetFirstPersonCamera()->GetForwardVector().GetSafeNormal2D();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(WreckLurker), false, C);
	// Prefer an alcove ahead and off to the side where the lamp barely reaches; failing that, one out of sight.
	const FVector* Best = nullptr;
	float BestScore = -1e9f;
	for (const FVector& P : Points)
	{
		const float Dist = FVector::Dist2D(P, Eye);
		if (Dist < 450.0f || Dist > 1800.0f || FMath::Abs(P.Z - C->GetActorLocation().Z) > 250.0f)
		{
			continue;
		}
		const float Cos = FVector::DotProduct((P - Eye).GetSafeNormal2D(), Fwd);
		FHitResult Hit;
		const bool bVisible = !GetWorld()->LineTraceSingleByChannel(Hit, Eye, P + FVector(0, 0, 120.0f), ECC_Visibility, Params);
		const float Score = (bVisible ? (Cos > 0.5f && Cos < 0.95f ? 3.0f : 0.5f) : 1.5f) + FMath::FRand() - Dist / 2000.0f;
		if (Score > BestScore)
		{
			BestScore = Score;
			Best = &P;
		}
	}
	if (!Best)
	{
		return false;
	}
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AHallucinationPhantom* Lurker = GetWorld()->SpawnActor<AHallucinationPhantom>(AHallucinationPhantom::StaticClass(), *Best, FRotator::ZeroRotator, SpawnParams);
	if (!Lurker)
	{
		return false;
	}
	// Half the time it just watches from the alcove and is gone when you look; the other half it hunts you.
	if (FMath::FRand() < 0.5f)
	{
		Lurker->InitPeeker(C, Threat, (Eye - *Best).GetSafeNormal2D());
		Caption(TEXT("[something crouched in the alcove]"));
	}
	else
	{
		Lurker->InitStalker(C, Threat);
		Caption(TEXT("[it is in here with you]"));
	}
	if (UMarsAudioManager* Audio = C->GetAudioManager())
	{
		Audio->PlayWetClicks(*Best);
		Audio->PlayDreadDrone();
	}
	LastPhantomType = EPhantomType::ShadowFigure;
	LastPhantomTime = GetWorld()->GetTimeSeconds();
	return true;
}

bool UHallucinationDirectorComponent::StartBulkheadKnocks()
{
	const AMarsCharacter* C = Cast<AMarsCharacter>(GetOwner());
	if (!C || !C->GetFirstPersonCamera() || KnocksLeft > 0)
	{
		return false;
	}
	// Knocking inside the wall beside you, moving along with you, getting closer - then it is behind you.
	const FVector Fwd = C->GetFirstPersonCamera()->GetForwardVector().GetSafeNormal2D();
	const FVector Side = FVector(-Fwd.Y, Fwd.X, 0.0f) * (FMath::RandBool() ? 1.0f : -1.0f);
	KnockPos = C->GetActorLocation() + Side * 260.0f - Fwd * 500.0f + FVector(0, 0, 40.0f);
	KnockStep = Fwd * 140.0f - Side * 25.0f;
	KnocksLeft = FMath::RandRange(4, 6);
	KnockTimer = 0.2f;
	Caption(TEXT("[knocking inside the wall, keeping pace with you]"));
	return true;
}

void UHallucinationDirectorComponent::UpdateKnocks(float DeltaTime)
{
	if (KnocksLeft <= 0)
	{
		return;
	}
	KnockTimer -= DeltaTime;
	if (KnockTimer > 0.0f)
	{
		return;
	}
	AMarsCharacter* C = Cast<AMarsCharacter>(GetOwner());
	if (!C)
	{
		KnocksLeft = 0;
		return;
	}
	KnockTimer = FMath::FRandRange(0.9f, 1.6f);
	if (UMarsAudioManager* Audio = C->GetAudioManager())
	{
		Audio->PlayPhantom(EPhantomType::HullKnocking, KnockPos, 1.0f);
	}
	KnockPos += KnockStep;
	--KnocksLeft;
	if (KnocksLeft == 0)
	{
		SpawnStalker(FMath::Max(LastThreat, 0.5f));
	}
}

bool UHallucinationDirectorComponent::SpawnVentCrawler(float Threat)
{
	AMarsCharacter* C = Cast<AMarsCharacter>(GetOwner());
	const AMarsBaseModule* M = C ? C->GetCurrentModule() : nullptr;
	if (!M || !C->GetFirstPersonCamera())
	{
		return false;
	}
	const FTransform Xf = M->GetActorTransform();
	const float HL = M->RoomSize.X * 0.5f - 55.0f, HW = M->RoomSize.Y * 0.5f - 55.0f, H = M->RoomSize.Z - 18.0f;
	const FVector Eye = C->GetFirstPersonCamera()->GetComponentLocation();
	const FVector Fwd = C->GetFirstPersonCamera()->GetForwardVector().GetSafeNormal2D();
	// The vent grille in the ceiling corner you can (just) see.
	FVector Best = FVector::ZeroVector, BestLocal = FVector::ZeroVector;
	float BestScore = -1e9f;
	for (int32 sx = -1; sx <= 1; sx += 2)
	{
		for (int32 sy = -1; sy <= 1; sy += 2)
		{
			const FVector Local(sx * HL, sy * HW, H);
			const FVector W = Xf.TransformPosition(Local);
			const float Dist = FVector::Dist2D(W, Eye);
			if (Dist < 350.0f)
			{
				continue;
			}
			const float Score = FVector::DotProduct((W - Eye).GetSafeNormal2D(), Fwd) * 2.0f + FMath::Min(Dist, 900.0f) / 600.0f;
			if (Score > BestScore)
			{
				BestScore = Score;
				Best = W;
				BestLocal = Local;
			}
		}
	}
	if (BestScore < -1e8f)
	{
		return false;
	}
	const FVector Floor = Xf.TransformPosition(FVector(BestLocal.X * 0.65f, BestLocal.Y * 0.4f, 0.0f));
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AHallucinationPhantom* Crawler = GetWorld()->SpawnActor<AHallucinationPhantom>(AHallucinationPhantom::StaticClass(), Best, FRotator::ZeroRotator, P);
	if (!Crawler)
	{
		return false;
	}
	Crawler->InitVentCrawler(C, Threat, Best, Floor);
	if (UMarsAudioManager* Audio = C->GetAudioManager())
	{
		Audio->PlayPhantom(EPhantomType::MetalScraping, Best, 1.0f);
		Audio->PlayWetClicks(Best);
		Audio->PlayDreadDrone();
	}
	Caption(TEXT("[something is crawling out of the ceiling duct]"));
	LastPhantomType = EPhantomType::ShadowFigure;
	LastPhantomTime = GetWorld()->GetTimeSeconds();
	return true;
}

void UHallucinationDirectorComponent::SpawnStalker(float Threat)
{
	AMarsCharacter* C = Cast<AMarsCharacter>(GetOwner());
	if (!C || !C->GetFirstPersonCamera())
	{
		return;
	}
	const FVector Eye = C->GetFirstPersonCamera()->GetComponentLocation();
	const float ViewYaw = C->GetFirstPersonCamera()->GetComponentRotation().Yaw;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(StalkerPlacement), false, C);
	// Behind you first, then off to the sides, then far down the corridor ahead - and if the station is too
	// cramped for any of that, simply five metres behind you.
	const float Offsets[] = { 180.0f, 155.0f, 205.0f, 115.0f, -115.0f, 0.0f, 20.0f, -20.0f };
	FVector Where = FVector::ZeroVector;
	bool bFound = false;
	for (const float Off : Offsets)
	{
		const FVector Dir = FRotator(0.0f, ViewYaw + Off + FMath::FRandRange(-12.0f, 12.0f), 0.0f).Vector();
		float Dist = FMath::Abs(Off) < 30.0f ? FMath::FRandRange(900.0f, 1400.0f) : FMath::FRandRange(650.0f, 1200.0f);
		FHitResult Hit;
		if (GetWorld()->LineTraceSingleByChannel(Hit, Eye, Eye + Dir * Dist, ECC_Visibility, Params))
		{
			Dist = Hit.Distance - 80.0f;
		}
		if (Dist < 420.0f)
		{
			continue;
		}
		const FVector Candidate = Eye + Dir * Dist;
		if (GetWorld()->LineTraceSingleByChannel(Hit, Candidate, Candidate - FVector(0, 0, 500.0f), ECC_Visibility, Params))
		{
			Where = Hit.ImpactPoint;
			bFound = true;
			break;
		}
	}
	if (!bFound)
	{
		Where = C->GetActorLocation() - FRotator(0.0f, ViewYaw, 0.0f).Vector() * 500.0f - FVector(0, 0, C->GetSimpleCollisionHalfHeight());
	}
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (AHallucinationPhantom* Stalker = GetWorld()->SpawnActor<AHallucinationPhantom>(AHallucinationPhantom::StaticClass(), Where, FRotator::ZeroRotator, P))
	{
		Stalker->InitStalker(C, Threat);
		if (UMarsAudioManager* Audio = C->GetAudioManager())
		{
			Audio->PlayPhantom(EPhantomType::Footsteps, Where, 1.0f);
			Audio->PlayWetClicks(Where);
		}
		Caption(TEXT("[slow footsteps behind you]"));
		LastPhantomType = EPhantomType::ShadowFigure;
		LastPhantomTime = GetWorld()->GetTimeSeconds();
	}
}

void UHallucinationDirectorComponent::SpawnRoadGhost(AMarsTrackedRover* Rover)
{
	if (!Rover)
	{
		return;
	}
	const FRotator Heading(0.0f, Rover->GetActorRotation().Yaw, 0.0f);
	const FVector Right = FRotationMatrix(Heading).GetUnitAxis(EAxis::Y);
	FVector Where = Rover->GetActorLocation() + Heading.Vector() * FMath::FRandRange(4500.0f, 7000.0f) + Right * FMath::FRandRange(-700.0f, 700.0f);
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(RoadGhost), false, Rover);
	if (GetWorld()->LineTraceSingleByChannel(Hit, Where + FVector(0, 0, 3000.0f), Where - FVector(0, 0, 30000.0f), ECC_WorldStatic, Params))
	{
		Where = Hit.ImpactPoint;
	}
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (AHallucinationPhantom* Ghost = GetWorld()->SpawnActor<AHallucinationPhantom>(AHallucinationPhantom::StaticClass(), Where, FRotator::ZeroRotator, P))
	{
		Ghost->InitRoadGhost(Rover, 16.0f);
		if (const AMarsCharacter* C = Cast<AMarsCharacter>(GetOwner()))
		{
			if (UMarsAudioManager* Audio = C->GetAudioManager())
			{
				Audio->PlayDreadDrone();
				Audio->PlayPhantom(EPhantomType::HullKnocking, Rover->GetActorLocation(), 0.8f);
			}
		}
		Caption(TEXT("[something is standing in the track ahead]"));
	}
}

void UHallucinationDirectorComponent::HandlePhantom(EPhantomType Type, float Intensity)
{
	LastPhantomType = Type;
	LastPhantomTime = GetWorld()->GetTimeSeconds();

	if (AMarsCharacter* Character = Cast<AMarsCharacter>(GetOwner()))
	{
		if (UPlayerBiometricsComponent* Bio = Character->GetBiometrics())
		{
			Bio->NotifyStartle(0.15f + 0.25f * Intensity);
		}
	}

	if (Type == EPhantomType::ShadowFigure || Type == EPhantomType::PeripheralMovement)
	{
		SpawnVisualPhantom(Type, Intensity);
	}
	else
	{
		PlayAudioPhantom(Type, Intensity);
	}
}

void UHallucinationDirectorComponent::HandleCherenkovFlash(float Strength)
{
	if (const AMarsCharacter* Character = Cast<AMarsCharacter>(GetOwner()))
	{
		if (Character->RetroPostProcess)
		{
			Character->RetroPostProcess->TriggerCherenkovFlash(Strength);
		}
		if (UMarsAudioManager* Audio = Character->GetAudioManager())
		{
			Audio->PlayCherenkovZap(Strength);
		}
	}
}

bool UHallucinationDirectorComponent::FindPhantomLocation(EPhantomType Type, FVector& OutLocation) const
{
	const AMarsCharacter* Character = Cast<AMarsCharacter>(GetOwner());
	if (!Character || !Character->GetFirstPersonCamera())
	{
		return false;
	}
	const UCameraComponent* Camera = Character->GetFirstPersonCamera();
	const FVector Eye = Camera->GetComponentLocation();
	const float ViewYaw = Camera->GetComponentRotation().Yaw;

	// Peripheral vision (> ~50 deg) for darting shapes; figures stand at the far end of a corridor or behind.
	const float YawOffset = Type == EPhantomType::PeripheralMovement
		? FMath::FRandRange(50.0f, 85.0f) * (FMath::RandBool() ? 1.0f : -1.0f)
		: (FMath::RandBool() ? FMath::FRandRange(-35.0f, 35.0f) : FMath::FRandRange(140.0f, 220.0f));

	const FVector Direction = FRotator(0.0f, ViewYaw + YawOffset, 0.0f).Vector();
	float Distance = FMath::FRandRange(350.0f, 1100.0f);

	FCollisionQueryParams Params(SCENE_QUERY_STAT(PhantomPlacement), false, Character);
	FHitResult Hit;
	if (GetWorld()->LineTraceSingleByChannel(Hit, Eye, Eye + Direction * Distance, ECC_Visibility, Params))
	{
		Distance = Hit.Distance - 60.0f;
	}
	if (Distance < 280.0f)
	{
		return false;
	}

	const FVector Candidate = Eye + Direction * Distance;
	if (GetWorld()->LineTraceSingleByChannel(Hit, Candidate, Candidate - FVector(0, 0, 400.0f), ECC_Visibility, Params))
	{
		OutLocation = Hit.ImpactPoint + FVector(0, 0, 92.0f);
		return true;
	}
	return false;
}

void UHallucinationDirectorComponent::SpawnVisualPhantom(EPhantomType Type, float Intensity)
{
	FVector Location;
	if (!PhantomClass || !FindPhantomLocation(Type, Location))
	{
		PlayAudioPhantom(EPhantomType::Footsteps, Intensity);
		return;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (Type == EPhantomType::ShadowFigure)
	{
		// Full 3D cognitive phantom (at most two at once).
		int32 Alive = 0;
		for (TActorIterator<AHallucinationPhantom> It(GetWorld()); It; ++It)
		{
			++Alive;
		}
		if (Alive < 2)
		{
			if (AHallucinationPhantom* Creature = GetWorld()->SpawnActor<AHallucinationPhantom>(AHallucinationPhantom::StaticClass(), Location - FVector(0, 0, 92.0f), FRotator::ZeroRotator, Params))
			{
				Creature->InitPhantom(Cast<APawn>(GetOwner()), Intensity);
			}
		}
	}
	else if (AMarsPhantomActor* Phantom = GetWorld()->SpawnActor<AMarsPhantomActor>(PhantomClass, Location, FRotator::ZeroRotator, Params))
	{
		Phantom->InitPhantom(Cast<APawn>(GetOwner()), Type, Intensity, FMath::FRandRange(1.0f, 2.0f));
	}
	if (const AMarsCharacter* Character = Cast<AMarsCharacter>(GetOwner()))
	{
		if (UMarsAudioManager* Audio = Character->GetAudioManager())
		{
			Audio->SpikeTinnitus(0.03f);
		}
	}
}

void UHallucinationDirectorComponent::PlayAudioPhantom(EPhantomType Type, float Intensity)
{
	const AMarsCharacter* Character = Cast<AMarsCharacter>(GetOwner());
	if (!Character)
	{
		return;
	}

	// Behind the player, usually beyond a bulkhead.
	const FVector Offset = FRotator(0.0f, Character->GetControlRotation().Yaw + FMath::FRandRange(100.0f, 260.0f), 0.0f).Vector() * FMath::FRandRange(250.0f, 700.0f);
	if (UMarsAudioManager* Audio = Character->GetAudioManager())
	{
		Audio->PlayPhantom(Type, Character->GetActorLocation() + Offset, Intensity);
	}

	switch (Type)
	{
	case EPhantomType::Footsteps:     Caption(TEXT("[footsteps behind you]")); break;
	case EPhantomType::HullKnocking:  Caption(TEXT("[slow knocks on the outer hull]")); break;
	case EPhantomType::MetalScraping: Caption(TEXT("[metal scraping behind the bulkhead]")); break;
	case EPhantomType::Whisper:
	{
		// The voice is his own guilt: the greenhouse heating plant, the winter he was sixteen. It starts with his
		// name and, as the disease deepens, finds its way back to the fire.
		static const TCHAR* const Whispers[] =
		{
			TEXT("[someone whispers your name]"),
			TEXT("[a whisper, close: \"Davey...\"]"),
			TEXT("[a whisper in your father's voice: \"check the heaters, son\"]"),
			TEXT("[a whisper: \"you smelled the smoke first\"]"),
			TEXT("[a whisper: \"you saved the crop\"]"),
			TEXT("[your father, very quietly: \"it's warm in here, Davey\"]"),
		};
		const int32 Stage = Character->GetBiometrics() ? Character->GetBiometrics()->GetStageIndex() : 0;
		const int32 Count = FMath::Clamp(2 + Stage, 2, static_cast<int32>(UE_ARRAY_COUNT(Whispers)));
		Caption(Whispers[FMath::RandRange(0, Count - 1)]);
		break;
	}
	case EPhantomType::RadioVoice:    Caption(TEXT("[radio: \"...let us in...\"]")); break;
	default: break;
	}
}

void UHallucinationDirectorComponent::UpdateStructuralGroans(float DeltaTime)
{
	const AMarsCharacter* Character = Cast<AMarsCharacter>(GetOwner());
	const AMarsBaseModule* Module = Character ? Character->GetCurrentModule() : nullptr;
	if (!Module || Module->SealTemperatureC >= Module->SealCriticalTemperatureC)
	{
		return;
	}

	// Real thermal contraction of the frame at -80 C nights: colder seals groan more often.
	const float ColdFactor = FMath::Clamp((Module->SealCriticalTemperatureC - Module->SealTemperatureC) / 20.0f, 0.2f, 2.0f);
	if (FMath::FRand() < 1.0f - FMath::Exp(-GroanChancePerSecond * ColdFactor * DeltaTime))
	{
		if (UMarsAudioManager* Audio = Character->GetAudioManager())
		{
			const FVector WallPoint = Module->GetActorLocation() + FMath::VRand() * 300.0f;
			Audio->PlayHullGroan(WallPoint, 0.6f + 0.3f * ColdFactor);
		}
		Caption(TEXT("[the hull groans as it contracts]"));
	}
}

void UHallucinationDirectorComponent::Caption(const TCHAR* Text)
{
	if (bShowCaptions)
	{
		if (AMarsCharacter* Character = Cast<AMarsCharacter>(GetOwner()))
		{
			Character->ShowNotification(FText::FromString(Text), 3.0f);
		}
	}
}

bool UHallucinationDirectorComponent::HasRecentPhantom(float WithinSeconds) const
{
	return GetWorld() && GetWorld()->GetTimeSeconds() - LastPhantomTime <= WithinSeconds;
}

FString UHallucinationDirectorComponent::GetLastPhantomDescription() const
{
	switch (LastPhantomType)
	{
	case EPhantomType::ShadowFigure:       return TEXT("I saw a tall dark figure standing at the end of the corridor.");
	case EPhantomType::PeripheralMovement: return TEXT("Something just moved past me, fast.");
	case EPhantomType::Footsteps:          return TEXT("I heard footsteps right behind me.");
	case EPhantomType::HullKnocking:       return TEXT("Something is knocking on the outside of the hull.");
	case EPhantomType::Whisper:            return TEXT("Someone whispered my name.");
	case EPhantomType::RadioVoice:         return TEXT("There's a voice on the radio asking to be let in.");
	case EPhantomType::MetalScraping:      return TEXT("Something is dragging metal behind the bulkhead.");
	default:                               return TEXT("Something is wrong.");
	}
}

// ----------------------------------------------------------------------------
// Doorway / corner peekers (untreated disease, sleep deprivation, toxicity)
// ----------------------------------------------------------------------------

bool UHallucinationDirectorComponent::FindPeekSpot(FVector& OutLocation, FVector& OutLean) const
{
	const AMarsCharacter* C = Cast<AMarsCharacter>(GetOwner());
	const AMarsBaseModule* M = C ? C->GetCurrentModule() : nullptr;
	if (!M || !C->GetFirstPersonCamera())
	{
		return false;
	}
	const FVector Eye = C->GetFirstPersonCamera()->GetComponentLocation();
	const FVector Fwd = C->GetFirstPersonCamera()->GetForwardVector().GetSafeNormal2D();
	const FTransform Xf = M->GetActorTransform();
	const float HL = M->RoomSize.X * 0.5f, HW = M->RoomSize.Y * 0.5f, T = M->WallThickness;

	struct FDoor { FVector Center; FVector Normal; FVector Along; float Width; };
	TArray<FDoor> Doors;
	if (M->bFrontDoorway) { Doors.Add({ FVector(HL + T, 0, 0), FVector(1, 0, 0), FVector(0, 1, 0), static_cast<float>(M->DoorwaySize.X) }); }
	if (M->bBackDoorway) { Doors.Add({ FVector(-HL - T, 0, 0), FVector(-1, 0, 0), FVector(0, 1, 0), static_cast<float>(M->DoorwaySize.X) }); }
	if (M->bRightDoorway) { Doors.Add({ FVector(M->RightDoorwayOffset, HW + T, 0), FVector(0, 1, 0), FVector(1, 0, 0), static_cast<float>(M->SideDoorwaySize.X) }); }
	if (M->bLeftDoorway) { Doors.Add({ FVector(M->LeftDoorwayOffset, -HW - T, 0), FVector(0, -1, 0), FVector(1, 0, 0), static_cast<float>(M->SideDoorwaySize.X) }); }

	// A doorway at the edge of vision (20-60 degrees off centre), 4-20 m away.
	TArray<const FDoor*> Candidates;
	for (const FDoor& D : Doors)
	{
		const FVector World = Xf.TransformPosition(D.Center);
		const FVector To = (World - Eye).GetSafeNormal2D();
		const float Dist = FVector::Dist2D(World, Eye);
		const float Cos = FVector::DotProduct(To, Fwd);
		if (Dist > 400.0f && Dist < 2000.0f && Cos < 0.94f && Cos > 0.5f)
		{
			Candidates.Add(&D);
		}
	}
	if (Candidates.Num() == 0)
	{
		return false;
	}
	const FDoor& D = *Candidates[FMath::RandRange(0, Candidates.Num() - 1)];
	const float Side = FMath::RandBool() ? 1.0f : -1.0f;
	// Just behind the jamb, in the next compartment, leaning into the opening.
	const FVector Local = D.Center + D.Normal * 45.0f + D.Along * Side * (D.Width * 0.5f + 32.0f);
	OutLocation = Xf.TransformPosition(Local);
	OutLocation.Z = M->GetActorLocation().Z;
	OutLean = Xf.TransformVectorNoScale(-D.Along * Side);
	return true;
}

void UHallucinationDirectorComponent::UpdatePeekers(float DeltaTime)
{
	const AMarsCharacter* C = Cast<AMarsCharacter>(GetOwner());
	const UPlayerBiometricsComponent* Bio = C ? C->GetBiometrics() : nullptr;
	if (!Bio || Bio->IsDead() || C->IsSleeping())
	{
		return;
	}
	const float Severity = FMath::Max(Bio->GetNeglect01(), Bio->NarrativeEscalation * 0.6f);
	if (Severity < 0.35f)
	{
		PeekTimer = FMath::Max(PeekTimer, 20.0f);
		return;
	}
	PeekTimer -= DeltaTime;
	if (PeekTimer > 0.0f)
	{
		return;
	}
	PeekTimer = FMath::Lerp(55.0f, 14.0f, FMath::Clamp((Severity - 0.35f) / 0.65f, 0.0f, 1.0f)) * FMath::FRandRange(0.7f, 1.3f);
	for (TActorIterator<AHallucinationPhantom> It(GetWorld()); It; ++It)
	{
		return; // one manifestation at a time
	}
	FVector Where, Lean;
	if (!FindPeekSpot(Where, Lean))
	{
		return;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (AHallucinationPhantom* P = GetWorld()->SpawnActor<AHallucinationPhantom>(AHallucinationPhantom::StaticClass(), Where, FRotator::ZeroRotator, Params))
	{
		P->InitPeeker(Cast<APawn>(GetOwner()), Severity, Lean);
		if (UMarsAudioManager* Audio = C->GetAudioManager())
		{
			Audio->PlayWetClicks(Where);
			if (FMath::FRand() < 0.35f)
			{
				Audio->PlayDreadDrone();
			}
		}
	}
}

void UHallucinationDirectorComponent::UpdateHorrorAmbience(float DeltaTime)
{
	AMarsCharacter* C = Cast<AMarsCharacter>(GetOwner());
	const UPlayerBiometricsComponent* Bio = C ? C->GetBiometrics() : nullptr;
	if (!Bio || Bio->IsDead() || C->IsSleeping())
	{
		return;
	}
	const float Severity = FMath::Max(Bio->GetNeglect01(), Bio->NarrativeEscalation * 0.6f);
	UMarsAudioManager* Audio = C->GetAudioManager();

	// Breathing in your helmet that is not your own.
	if (Severity >= 0.5f && C->GetSuit() && C->GetSuit()->IsHelmetSealed())
	{
		RaspTimer -= DeltaTime;
		if (RaspTimer <= 0.0f && Audio)
		{
			RaspTimer = FMath::FRandRange(70.0f, 140.0f) * (1.4f - Severity);
			Audio->PlayHelmetRasp();
		}
	}
	// Sub-bass dread swells.
	if (Severity >= 0.4f)
	{
		DroneTimer -= DeltaTime;
		if (DroneTimer <= 0.0f && Audio)
		{
			DroneTimer = FMath::FRandRange(50.0f, 110.0f);
			Audio->PlayDreadDrone();
		}
	}
	// Doors that open on their own (something walking the station).
	if (Severity >= 0.45f)
	{
		GhostDoorTimer -= DeltaTime;
		if (GhostDoorTimer <= 0.0f)
		{
			GhostDoorTimer = FMath::FRandRange(45.0f, 100.0f) * (1.3f - Severity);
			const FVector Eye = C->GetFirstPersonCamera()->GetComponentLocation();
			const FVector Fwd = C->GetFirstPersonCamera()->GetForwardVector();
			AMarsBulkheadDoor* Best = nullptr;
			for (TActorIterator<AMarsBulkheadDoor> It(GetWorld()); It; ++It)
			{
				const FVector To = It->GetActorLocation() + FVector(0, 0, 120.0f) - Eye;
				const float Dist = To.Size();
				if (Dist > 400.0f && Dist < 1800.0f && FVector::DotProduct(To.GetSafeNormal(), Fwd) > 0.4f && !It->IsJammed() && !It->IsOpen())
				{
					Best = *It;
					break;
				}
			}
			if (Best)
			{
				Best->GhostOpen();
				if (Audio && FMath::FRand() < 0.5f)
				{
					Audio->PlayWetClicks(Best->GetActorLocation());
				}
			}
		}
	}
}
