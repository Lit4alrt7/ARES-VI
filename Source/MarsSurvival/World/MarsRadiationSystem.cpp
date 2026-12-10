#include "World/MarsRadiationSystem.h"

#include "MarsSurvival.h"
#include "AI/AriaSubsystem.h"
#include "Core/MarsHints.h"
#include "Player/EVASuitComponent.h"
#include "Player/MarsCharacter.h"
#include "Vehicles/MarsTrackedRover.h"
#include "World/MarsEnvironmentSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	const float RadThresholds[] = { 0.0f, 0.5f, 3.0f, 10.0f };

	const TCHAR* PickLine(std::initializer_list<const TCHAR*> Lines)
	{
		const int32 N = static_cast<int32>(Lines.size());
		return *(Lines.begin() + FMath::RandRange(0, N - 1));
	}
}

UMarsRadiationSystem* UMarsRadiationSystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UMarsRadiationSystem>() : nullptr;
}

void UMarsRadiationSystem::Deinitialize()
{
	if (AMarsCharacter* C = AppliedTo.Get())
	{
		C->AddHazardDoseRate(-AppliedRate);
	}
	AppliedRate = 0.0f;
	AppliedTo.Reset();
	Sources.Reset();
	Super::Deinitialize();
}

FString UMarsRadiationSystem::LevelName(EMarsRadLevel InLevel)
{
	switch (InLevel)
	{
	case EMarsRadLevel::Elevated: return TEXT("ELEVATED");
	case EMarsRadLevel::High:     return TEXT("HIGH");
	case EMarsRadLevel::Severe:   return TEXT("SEVERE");
	default:                      return TEXT("BACKGROUND");
	}
}

void UMarsRadiationSystem::AddSource(AActor* Owner, const FVector& Location, float PeakMsvPerHour, float RadiusCm, const FString& Label)
{
	FMarsRadSource S;
	S.Owner = Owner;
	S.Location = Location;
	S.PeakMsvPerHour = FMath::Max(PeakMsvPerHour, 0.0f);
	S.RadiusCm = FMath::Max(RadiusCm, 100.0f);
	S.Label = Label;
	Sources.Add(S);
}

void UMarsRadiationSystem::RemoveSourcesOf(const AActor* Owner)
{
	Sources.RemoveAll([Owner](const FMarsRadSource& S) { return !S.Owner.IsValid() || S.Owner.Get() == Owner; });
}

void UMarsRadiationSystem::SetSourceScale(const AActor* Owner, float InScale)
{
	for (FMarsRadSource& S : Sources)
	{
		if (S.Owner.Get() == Owner)
		{
			S.Scale = FMath::Max(InScale, 0.0f);
		}
	}
}

float UMarsRadiationSystem::GetRateAt(const FVector& Location, const AActor* IgnoreActor) const
{
	const UWorld* World = GetWorld();
	float Total = 0.0f;
	for (const FMarsRadSource& S : Sources)
	{
		const float D = FVector::Dist(S.Location, Location);
		if (D >= S.RadiusCm)
		{
			continue;
		}
		// Inverse square from one metre, tapered to nothing at the source's radius.
		const float Meters = FMath::Max(D / 100.0f, 1.0f);
		float Rate = S.PeakMsvPerHour * S.Scale / (Meters * Meters);
		Rate *= 1.0f - FMath::SmoothStep(S.RadiusCm * 0.55f, S.RadiusCm, D);
		if (Rate < 0.005f)
		{
			continue;
		}
		// Bulkheads: anything solid between the source and you cuts it hard (start just off the source housing).
		if (World && D > 60.0f)
		{
			FCollisionQueryParams Params(SCENE_QUERY_STAT(RadShielding), false, IgnoreActor);
			if (IgnoreActor && IgnoreActor->GetAttachParentActor())
			{
				Params.AddIgnoredActor(IgnoreActor->GetAttachParentActor());
			}
			const FVector From = S.Location + (Location - S.Location).GetSafeNormal() * 50.0f;
			FHitResult Hit;
			if (World->LineTraceSingleByChannel(Hit, From, Location, ECC_Visibility, Params))
			{
				Rate *= 0.3f;
			}
		}
		Total += Rate;
	}
	return Total;
}

AMarsCharacter* UMarsRadiationSystem::FindPlayer() const
{
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (AMarsCharacter* C = Cast<AMarsCharacter>(Pawn))
	{
		return C;
	}
	if (const AMarsTrackedRover* Rover = Cast<AMarsTrackedRover>(Pawn))
	{
		return Rover->GetDriver();
	}
	return nullptr;
}

void UMarsRadiationSystem::Tick(float DeltaTime)
{
	AriaCooldown = FMath::Max(AriaCooldown - DeltaTime, 0.0f);
	Accum += DeltaTime;
	if (Accum < 0.2f)
	{
		return;
	}
	const float Dt = FMath::Min(Accum, 1.0f);
	Accum = 0.0f;

	AMarsCharacter* C = FindPlayer();
	float Rate = 0.0f;
	NearestLabel.Reset();
	if (C && !C->IsDead() && Sources.Num() > 0)
	{
		const FVector At = C->GetActorLocation() + FVector(0.0f, 0.0f, 40.0f);
		Rate = GetRateAt(At, C);

		// Storms add secondary particles (same idea as the surface hotspots).
		if (const UMarsEnvironmentSubsystem* Env = GetWorld()->GetSubsystem<UMarsEnvironmentSubsystem>())
		{
			Rate *= FMath::Lerp(1.0f, 1.8f, Env->GetStormIntensity()) * (Env->IsSolarParticleEventActive() ? 1.5f : 1.0f);
		}

		// Shielding: the rover cab, or the suit's shield layer (which pays for it).
		UEVASuitComponent* Suit = C->GetSuit();
		if (const AMarsTrackedRover* Rover = Cast<AMarsTrackedRover>(C->GetAttachParentActor()))
		{
			Rate *= Rover->GetRadiationTransmission();
		}
		else if (Suit)
		{
			Rate *= Suit->GetShieldTransmission();
			if (Suit->IsSuitDonned() && Rate > 0.15f)
			{
				const float Before = Suit->ShieldStrain;
				Suit->AddShieldStrain(Rate * Dt / 2400.0f);
				if (Before < 0.5f && Suit->ShieldStrain >= 0.5f)
				{
					if (UAriaSubsystem* Aria = GetWorld()->GetSubsystem<UAriaSubsystem>())
					{
						Aria->SayScripted(TEXT("Your suit's radiation layer is half spent. It's still working, but it's letting more through now. Service it at the EVA rack when you're home."));
					}
				}
				else if (Before < 0.85f && Suit->ShieldStrain >= 0.85f)
				{
					if (UAriaSubsystem* Aria = GetWorld()->GetSubsystem<UAriaSubsystem>())
					{
						Aria->SayHint(TEXT("Shield's nearly gone. From here on you're taking it raw, and your seals don't like it either. Get out of the field."));
					}
				}
			}
		}

		float BestContribution = 0.4f;
		for (const FMarsRadSource& S : Sources)
		{
			const float D = FVector::Dist(S.Location, At);
			if (D < S.RadiusCm && !S.Label.IsEmpty())
			{
				const float Meters = FMath::Max(D / 100.0f, 1.0f);
				const float Contribution = S.PeakMsvPerHour * S.Scale / (Meters * Meters);
				if (Contribution > BestContribution)
				{
					BestContribution = Contribution;
					NearestLabel = S.Label;
				}
			}
		}
	}
	PlayerRate = Rate;

	// Hand the dose to the body (delta, like the surface hotspots).
	if (AppliedTo.Get() != C)
	{
		if (AMarsCharacter* Old = AppliedTo.Get())
		{
			Old->AddHazardDoseRate(-AppliedRate);
		}
		AppliedRate = 0.0f;
		AppliedTo = C;
	}
	if (C)
	{
		C->AddHazardDoseRate(Rate - AppliedRate);
		AppliedRate = Rate;
	}

	// Exposure stress (rises fast, fades slowly): radiation makes the symptoms louder.
	const float Target = FMath::Clamp(Rate / 8.0f, 0.0f, 1.0f);
	Stress = Target > Stress ? FMath::Min(Stress + Dt * 0.25f, Target) : FMath::Max(Stress - Dt * 0.012f, Target);

	// Level with hysteresis (up at the threshold, down at 80 % of it).
	EMarsRadLevel NewLevel = EMarsRadLevel::Background;
	for (int32 i = 3; i >= 1; --i)
	{
		const bool bAlreadyHere = static_cast<int32>(Level) >= i;
		if (Rate >= RadThresholds[i] * (bAlreadyHere ? 0.8f : 1.0f))
		{
			NewLevel = static_cast<EMarsRadLevel>(i);
			break;
		}
	}
	if (NewLevel != Level)
	{
		const EMarsRadLevel Old = Level;
		Level = NewLevel;
		Announce(NewLevel, Old);
	}
	PeakSinceClear = Level == EMarsRadLevel::Background && Rate < 0.2f ? 0.0f : FMath::Max(PeakSinceClear, Rate);
}

void UMarsRadiationSystem::Announce(EMarsRadLevel NewLevel, EMarsRadLevel OldLevel)
{
	// The first field ever gets the tutorial instead of the level call-out (Severe still gets its warning).
	if (NewLevel >= EMarsRadLevel::Elevated && MarsHints::Trigger(this, TEXT("Radiation")) && NewLevel < EMarsRadLevel::Severe)
	{
		AriaCooldown = 25.0f;
		return;
	}
	UAriaSubsystem* Aria = GetWorld()->GetSubsystem<UAriaSubsystem>();
	if (!Aria)
	{
		return;
	}
	if (NewLevel > OldLevel)
	{
		// Severe always gets through; the gentler steps respect a cooldown so the voice does not chatter.
		if (NewLevel < EMarsRadLevel::Severe && AriaCooldown > 0.0f)
		{
			return;
		}
		AriaCooldown = 25.0f;
		switch (NewLevel)
		{
		case EMarsRadLevel::Elevated:
			Aria->SayScripted(PickLine({
				TEXT("Geiger's picking up. You're in a field now. Keep moving, and put metal between you and whatever's hot."),
				TEXT("Radiation's climbing. Not dangerous yet. Just don't linger."),
				TEXT("Hear that? That's the counter. Something around here is still hot.") }));
			break;
		case EMarsRadLevel::High:
			Aria->SayScripted(PickLine({
				TEXT("That's a lot of rads. Three an hour and rising. Do what you came to do, and keep a bulkhead between you and it."),
				TEXT("Your dose rate just jumped. Something in here is cracked open. Walls are your friends right now."),
				TEXT("High field. Your suit's shield is soaking it up, but it's a sponge, not a wall. Be quick.") }));
			break;
		case EMarsRadLevel::Severe:
			Aria->SayHint(PickLine({
				TEXT("Severe field. Every minute in here costs you. Grab it and go. Now."),
				TEXT("Ten an hour and climbing. Don't stand in its line of sight. Move."),
				TEXT("That source is wide open. Get what you need and get out of here, love. I mean it.") }));
			break;
		default:
			break;
		}
	}
	else if (NewLevel == EMarsRadLevel::Background && PeakSinceClear >= 3.0f && AriaCooldown <= 8.0f)
	{
		AriaCooldown = 20.0f;
		Aria->SayScripted(PickLine({
			TEXT("Okay. You're out of the worst of it. Breathe. I'm logging the dose."),
			TEXT("Counter's settling. Good. Let's not go back in there unless we have to."),
			TEXT("Clear. That was a big dose, but you kept it short. Scan yourself when you're home.") }));
	}
}
