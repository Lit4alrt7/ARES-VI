#include "Stations/MarsPackagingUnit.h"

#include "Audio/MarsAudioManager.h"
#include "Core/MarsNarrativeDirector.h"
#include "Player/MarsCharacter.h"
#include "Props/MarsPropBuilder.h"
#include "World/MarsCargoCrate.h"
#include "Components/PointLightComponent.h"
#include "Engine/World.h"

AMarsPackagingUnit::AMarsPackagingUnit()
{
	PrimaryActorTick.TickInterval = 0.0f; // the press animates smoothly
	StationName = TEXT("SAMPLE PACKAGING");
	PropKind = EMarsPropKind::None;       // custom model below
	ConsoleSize = FVector(80.0f, 120.0f, 180.0f);
	ScreenOffset = FVector(34.0f, -47.0f, 150.0f);
	ScreenTextSize = 2.6f;
	ScreenGlow->SetLightColor(ScreenSpill(FLinearColor(1.0f, 0.55f, 0.15f)));
}

void AMarsPackagingUnit::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	using S = EMarsPropShape;
	USceneComponent* R = Root;
	auto P = [](USceneComponent* Parent, S Shape, const FVector& L, const FVector& Sz, const FRotator& Rot, const FLinearColor& C, float E = 0.0f)
	{
		return AMarsPropBuilder::AddPart(Parent, Shape, L, Sz, Rot, C, E, false, NAME_None);
	};
	const FLinearColor PkShell(0.8f, 0.8f, 0.78f);
	const FLinearColor PkOrange(0.9f, 0.4f, 0.08f);
	const FLinearColor PkSteel(0.42f, 0.43f, 0.45f);
	const FLinearColor PkDark(0.07f, 0.07f, 0.08f);
	const FLinearColor PkHazard(0.95f, 0.72f, 0.08f);
	const FLinearColor PkChrome(0.78f, 0.79f, 0.82f);

	// Base cabinet with a hazard kick-plate and access panels.
	P(R, S::Box, FVector(0, 0, 43), FVector(70, 112, 86), FRotator::ZeroRotator, PkShell);
	P(R, S::Box, FVector(35.5f, 0, 82), FVector(2, 112, 8), FRotator::ZeroRotator, PkOrange);
	for (int32 s = 0; s < 8; ++s)
	{
		P(R, S::Box, FVector(35.6f, -49.0f + s * 14.0f, 6), FVector(1, 7, 10), FRotator(0, 0, 0), s % 2 == 0 ? PkHazard : PkDark);
	}
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		P(R, S::Box, FVector(35.4f, Side * 27.0f, 44), FVector(1.5f, 46, 56), FRotator::ZeroRotator, FLinearColor(0.7f, 0.71f, 0.7f)); // access panels
		P(R, S::Box, FVector(36.6f, Side * 27.0f, 64), FVector(1.5f, 10, 3), FRotator::ZeroRotator, PkDark);                             // latches
	}

	// Crate cradle with guide rails and rubber pads.
	P(R, S::Box, FVector(8, 0, 89), FVector(62, 72, 6), FRotator::ZeroRotator, PkSteel);
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		P(R, S::Box, FVector(8, Side * 34.0f, 95), FVector(62, 3, 8), FRotator::ZeroRotator, PkSteel);
		P(R, S::Box, FVector(8 + Side * 18.0f, 0, 92.5f), FVector(8, 60, 1.5f), FRotator::ZeroRotator, PkDark);
	}

	// Gantry and the hydraulic press platen (animated in Tick).
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		P(R, S::Box, FVector(8, Side * 52.0f, 134), FVector(10, 8, 92), FRotator::ZeroRotator, PkOrange);
		P(R, S::Cylinder, FVector(14, Side * 52.0f, 130), FVector(3, 3, 80), FRotator::ZeroRotator, FLinearColor(0.05f, 0.05f, 0.055f)); // hydraulic lines
	}
	P(R, S::Box, FVector(8, 0, 184), FVector(16, 114, 14), FRotator::ZeroRotator, PkOrange);
	P(R, S::Cylinder, FVector(8, 0, 172), FVector(18, 18, 14), FRotator::ZeroRotator, PkSteel);   // ram cylinder
	Platen = AMarsPropBuilder::AddPivot(R, FVector(8, 0, 160), FRotator::ZeroRotator, NAME_None);
	if (Platen)
	{
		P(Platen, S::Cylinder, FVector(0, 0, 8), FVector(8, 8, 26), FRotator::ZeroRotator, PkChrome);    // ram rod
		P(Platen, S::Box, FVector(0, 0, -4), FVector(52, 64, 8), FRotator::ZeroRotator, PkSteel);
		P(Platen, S::Box, FVector(0, 0, -9), FVector(48, 60, 2), FRotator::ZeroRotator, PkDark);      // seal gasket
	}

	// Label printer on the right post, control panel on the left with lit buttons, a monitor for the screen.
	P(R, S::Box, FVector(18, 58, 120), FVector(24, 14, 18), FRotator::ZeroRotator, PkSteel);
	P(R, S::Box, FVector(30.5f, 58, 116), FVector(1, 10, 2), FRotator::ZeroRotator, FLinearColor(1.0f, 0.4f, 0.1f), 3.0f); // printer slot glow
	P(R, S::Box, FVector(34, -47, 112), FVector(14, 28, 3), FRotator(-35, 0, 0), PkDark);
	const FLinearColor Lamps[4] = { FLinearColor(0.2f, 1.0f, 0.35f), FLinearColor(1.0f, 0.62f, 0.1f), FLinearColor(1.0f, 0.15f, 0.1f), FLinearColor(0.2f, 0.6f, 1.0f) };
	for (int32 b = 0; b < 4; ++b)
	{
		P(R, S::Cylinder, FVector(36, -56.0f + b * 6.0f, 114), FVector(3.6f, 3.6f, 1.6f), FRotator(55, 0, 0), Lamps[b], 2.5f);
	}
	P(R, S::Box, FVector(28, -47, 150), FVector(6, 32, 22), FRotator::ZeroRotator, PkDark);       // monitor housing
	P(R, S::Box, FVector(31.2f, -47, 150), FVector(0.6f, 28, 18), FRotator::ZeroRotator, FLinearColor(0.03f, 0.08f, 0.06f), 0.6f);
	AMarsPropBuilder::AddHardSurfaceDetail(R);
}

void AMarsPackagingUnit::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const bool bHolding = GetWorld()->GetTimeSeconds() - LastHold < 0.25;
	PressLift = FMath::FInterpTo(PressLift, bHolding ? Progress : 0.0f, DeltaTime, bHolding ? 12.0f : 3.0f);
	if (Platen)
	{
		Platen->SetRelativeLocation(FVector(8.0f, 0.0f, FMath::Lerp(160.0f, 138.0f, PressLift)));
	}
}

void AMarsPackagingUnit::Interact_Implementation(AMarsCharacter* C)
{
	if (!C)
	{
		return;
	}
	if (!C->IsCarrying())
	{
		C->ShowNotification(FText::FromString(TEXT("NOTHING TO PACK - BRING A RAW CORE FROM THE ROVER'S REAR CARGO HATCH")), 3.0f);
		Beep(C, 0.6f);
	}
	else if (C->IsCarriedCrated())
	{
		C->ShowNotification(FText::FromString(TEXT("ALREADY SEALED - CARRY THE CRATE TO THE XENOLAB ANALYZER (SEC-04)")), 3.0f);
		Beep(C, 0.8f);
	}
}

void AMarsPackagingUnit::InteractHold_Implementation(AMarsCharacter* C, float DeltaSeconds)
{
	if (!C || !C->IsCarrying() || C->IsCarriedCrated())
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now - LastHold > 0.25)
	{
		Progress = 0.0f;
		if (UMarsAudioManager* Audio = C->GetAudioManager())
		{
			Audio->PlayHydraulicSqueak(0.4f);
		}
	}
	LastHold = Now;
	const float Before = Progress;
	Progress = FMath::Min(Progress + DeltaSeconds / FMath::Max(SealSeconds, 0.5f), 1.0f);
	if (Before < 0.55f && Progress >= 0.55f)
	{
		if (UMarsAudioManager* Audio = C->GetAudioManager())
		{
			Audio->PlayAirlockHiss(GetActorLocation(), 0.8f); // pressurising the crate
		}
	}
	if (Progress < 1.0f)
	{
		return;
	}
	Progress = 0.0f;
	const EMarsItemType Item = C->GetCarriedItem();
	C->SetCarriedCrated(true);
	++Sealed;
	LastLabel = AMarsCargoCrate::CrateLabel(Item);
	if (UMarsAudioManager* Audio = C->GetAudioManager())
	{
		Audio->PlayRatchet();
	}
	Beep(C, 1.7f);
	C->ShowNotification(FText::FromString(FString::Printf(TEXT("SEALED: %s CONTAINMENT CRATE #%02d  -  CARRY IT TO THE XENOLAB ANALYZER (SEC-04)"),
		*AMarsCargoCrate::SampleName(Item).ToUpper(), Sealed)), 5.0f);
	if (const UEnum* ItemEnum = StaticEnum<EMarsItemType>())
	{
		UMarsNarrativeDirector::Report(this, FName(*(TEXT("Packaged_") + ItemEnum->GetNameStringByValue(static_cast<int64>(Item)))));
	}
}

FText AMarsPackagingUnit::GetInteractionPrompt_Implementation(AMarsCharacter* C) const
{
	if (C && C->IsCarrying() && !C->IsCarriedCrated())
	{
		return FText::FromString(Progress > 0.0f ? FString::Printf(TEXT("[Hold E] Sealing the containment crate...  %3.0f %%"), Progress * 100.0f)
			: FString::Printf(TEXT("[Hold E] Seal the %s into a pressurised containment crate"), *AMarsCargoCrate::SampleName(C->GetCarriedItem())));
	}
	return FText::FromString(TEXT("Sample packaging unit - bring a raw core from the rover's rear hatch"));
}

FString AMarsPackagingUnit::GetScreenText() const
{
	if (Progress > 0.0f)
	{
		return FString::Printf(TEXT("SEALING %3.0f%%\nP %.0f kPa"), Progress * 100.0f, 20.0f + Progress * 81.0f);
	}
	return Sealed > 0 ? FString::Printf(TEXT("CRATES %02d\n%s"), Sealed, *LastLabel.Left(16)) : FString(TEXT("PACKAGING\nREADY"));
}

int32 AMarsPackagingUnit::GetScreenStatus() const
{
	return Progress > 0.0f ? 1 : 0;
}
