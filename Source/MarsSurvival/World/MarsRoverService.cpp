#include "World/MarsRoverService.h"

#include "MarsSurvival.h"
#include "AI/AriaSubsystem.h"
#include "Audio/MarsAudioManager.h"
#include "Core/MarsHints.h"
#include "Core/MarsNarrativeDirector.h"
#include "Items/MarsInventoryComponent.h"
#include "Player/MarsCharacter.h"
#include "Props/MarsPropBuilder.h"
#include "Vehicles/MarsTrackedRover.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	const FLinearColor SvSteel(0.4f, 0.41f, 0.43f);
	const FLinearColor SvDark(0.07f, 0.075f, 0.08f);
	const FLinearColor SvYellow(0.88f, 0.66f, 0.1f);

	UStaticMeshComponent* SvPart(USceneComponent* Parent, EMarsPropShape Shape, const FVector& L, const FVector& S, const FRotator& R, const FLinearColor& C, float E = 0.0f, bool bCol = false, FName Tag = NAME_None)
	{
		return AMarsPropBuilder::AddPart(Parent, Shape, L, S, R, C, E, bCol, Tag == NAME_None ? FName(TEXT("NoDetail")) : Tag);
	}

	bool NeedsParts(EMarsRoverSystem S)
	{
		return S == EMarsRoverSystem::TreadL || S == EMarsRoverSystem::TreadR || S == EMarsRoverSystem::Hull;
	}

	FString Bar(float Health01)
	{
		const int32 N = FMath::Clamp(FMath::RoundToInt(Health01 * 10.0f), 0, 10);
		return FString::ChrN(N, TEXT('#')) + FString::ChrN(10 - N, TEXT('-'));
	}
}

AMarsRoverServiceTerminal::AMarsRoverServiceTerminal()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.05f;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void AMarsRoverServiceTerminal::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	using S = EMarsPropShape;
	USceneComponent* R = GetRootComponent();
	// Ballasted plinth, a tool cabinet, the service pylon with its slanted screen, an umbilical reel and a work lamp.
	SvPart(R, S::Box, FVector(0, 0, 6), FVector(120, 150, 12), FRotator::ZeroRotator, SvDark, 0.0f, true);
	SvPart(R, S::Box, FVector(-20, 0, 70), FVector(50, 90, 120), FRotator::ZeroRotator, SvSteel, 0.0f, true);
	for (int32 d = 0; d < 3; ++d)
	{
		SvPart(R, S::Box, FVector(5.5f, 0, 32.0f + d * 30.0f), FVector(1, 82, 26), FRotator::ZeroRotator, AMarsPropBuilder::ScaleRGB(SvSteel, 0.85f));
		SvPart(R, S::Box, FVector(6.5f, 0, 42.0f + d * 30.0f), FVector(1.5f, 30, 3), FRotator::ZeroRotator, SvDark);
	}
	SvPart(R, S::Box, FVector(-20, 0, 132), FVector(52, 96, 4), FRotator::ZeroRotator, SvYellow);
	SvPart(R, S::Box, FVector(-30, 0, 175), FVector(20, 70, 90), FRotator::ZeroRotator, SvSteel, 0.0f, true);
	SvPart(R, S::Box, FVector(-12, 0, 182), FVector(10, 76, 62), FRotator(-15, 0, 0), SvDark);
	SvPart(R, S::Box, FVector(-6.6f, 0, 183), FVector(1, 66, 52), FRotator(-15, 0, 0), FLinearColor(0.02f, 0.06f, 0.08f), 0.6f);
	// Six health bars on the screen (scaled by subsystem health in Tick).
	Bars.Reset();
	for (int32 b = 0; b < AMarsTrackedRover::NumSystems; ++b)
	{
		const float Z = 202.0f - b * 7.5f;
		SvPart(R, S::Box, FVector(-6.0f + (202.0f - Z) * 0.27f, -18.0f, Z), FVector(0.6f, 3, 4.5f), FRotator(-15, 0, 0), FLinearColor(1.0f, 0.62f, 0.1f), 1.5f);   // label tick
		Bars.Add(SvPart(R, S::Box, FVector(-6.0f + (202.0f - Z) * 0.27f, 8.0f, Z), FVector(0.6f, 40, 4.5f), FRotator(-15, 0, 0), FLinearColor(0.2f, 1.0f, 0.35f), 2.5f, false, TEXT("SvBar")));
	}
	// Umbilical reel and cable to the bay, a work lamp on a goose-neck.
	SvPart(R, S::Cylinder, FVector(-20, 52, 90), FVector(44, 44, 16), FRotator(0, 0, 90), SvDark);
	SvPart(R, S::Cylinder, FVector(-20, 61, 90), FVector(16, 16, 4), FRotator(0, 0, 90), SvYellow);
	SvPart(R, S::Cylinder, FVector(30, 60, 8), FVector(6, 6, 120), FRotator(90, 0, 0), SvDark);
	SvPart(R, S::Cylinder, FVector(-30, -36, 240), FVector(3, 3, 40), FRotator(30, 0, 0), SvSteel);
	SvPart(R, S::Cone, FVector(-14, -36, 258), FVector(14, 14, 12), FRotator(120, 0, 0), SvDark);
	SvPart(R, S::Sphere, FVector(-10, -36, 254), FVector(8, 8, 6), FRotator::ZeroRotator, FLinearColor(1.0f, 0.9f, 0.7f), 6.0f);
	SvPart(R, S::Box, FVector(-6.0f, 0, 126), FVector(1.2f, 92, 6), FRotator::ZeroRotator, SvYellow);
	AMarsPropBuilder::AddContactShadow(R);
}

AMarsTrackedRover* AMarsRoverServiceTerminal::FindRover() const
{
	for (TActorIterator<AMarsTrackedRover> It(GetWorld()); It; ++It)
	{
		if (!It->GetDriver() && FVector::Dist2D(It->GetActorLocation(), GetActorLocation()) < 2200.0f)
		{
			return *It;
		}
	}
	return nullptr;
}

FString AMarsRoverServiceTerminal::BuildReport(const AMarsTrackedRover* Rover, const AMarsCharacter* C) const
{
	if (!Rover)
	{
		return TEXT("RV-1 MULE // SERVICE BAY\nNO VEHICLE ON THE BAY.\nPark RV-1 on the pad and climb out to service it.");
	}
	const int32 Parts = C && C->GetInventory() ? C->GetInventory()->GetItemCount(EMarsItemType::SpareParts) : 0;
	FString Out = FString::Printf(TEXT("RV-1 MULE // SERVICE BAY\nEXPEDITION READINESS %d %%    MOTOR %.0f C%s\n"),
		FMath::RoundToInt(Rover->GetReadiness01() * 100.0f), Rover->GetMotorTempC(), Rover->IsOverheating() ? TEXT(" (DERATED)") : TEXT(""));
	for (int32 s = 0; s < AMarsTrackedRover::NumSystems; ++s)
	{
		const EMarsRoverSystem Sys = static_cast<EMarsRoverSystem>(s);
		const float W = Rover->GetWear(Sys);
		Out += FString::Printf(TEXT("%s %-18s %s %3d %%%s\n"), s == Selected ? TEXT(">") : TEXT(" "), *AMarsTrackedRover::SystemName(Sys), *Bar(1.0f - W),
			FMath::RoundToInt((1.0f - W) * 100.0f), NeedsParts(Sys) && W > 0.25f ? TEXT("  (overhaul: 1 part)") : TEXT(""));
	}
	Out += FString::Printf(TEXT("SPARE PARTS CARRIED: %d      E: next system   HOLD E: service"), Parts);
	return Out;
}

void AMarsRoverServiceTerminal::ShowReport(AMarsCharacter* C) const
{
	if (C)
	{
		C->ShowPanel(BuildReport(FindRover(), C), 10.0f);
	}
}

void AMarsRoverServiceTerminal::Interact_Implementation(AMarsCharacter* C)
{
	if (!C)
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	// First use in a while: start on the most worn subsystem.
	if (Now - LastUse > 30.0)
	{
		if (const AMarsTrackedRover* Rover = FindRover())
		{
			float Worst = -1.0f;
			for (int32 s = 0; s < AMarsTrackedRover::NumSystems; ++s)
			{
				const float W = Rover->GetWear(static_cast<EMarsRoverSystem>(s));
				if (W > Worst)
				{
					Worst = W;
					Selected = s;
				}
			}
		}
		LastUse = Now;
		ShowReport(C);
		MarsHints::Trigger(this, TEXT("RoverService"));
		UMarsNarrativeDirector::Report(this, TEXT("RoverServiceChecked"));
		return;
	}
	LastUse = Now;
	// A tap cycles the selection; a hold services (decided in Tick / InteractHold).
	bPendingTap = true;
	PressTime = Now;
	TapBy = C;
}

void AMarsRoverServiceTerminal::InteractHold_Implementation(AMarsCharacter* C, float DeltaSeconds)
{
	if (!C)
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	LastHold = Now;
	LastUse = Now;
	if (Now - PressTime < 0.3)
	{
		return;
	}
	bPendingTap = false;
	AMarsTrackedRover* Rover = FindRover();
	if (!Rover)
	{
		return;
	}
	Progress += DeltaSeconds / HoldSeconds();
	if (Progress >= 1.0f)
	{
		Progress = 0.0f;
		FinishService(C, Rover);
	}
}

void AMarsRoverServiceTerminal::FinishService(AMarsCharacter* C, AMarsTrackedRover* Rover)
{
	const EMarsRoverSystem Sys = static_cast<EMarsRoverSystem>(Selected);
	const float Before = Rover->GetWear(Sys);
	FString Note;
	if (Before < 0.03f)
	{
		Note = FString::Printf(TEXT("%s: NOTHING TO DO"), *AMarsTrackedRover::SystemName(Sys));
	}
	else if (NeedsParts(Sys))
	{
		UMarsInventoryComponent* Inv = C->GetInventory();
		if (Before > 0.25f && Inv && Inv->RemoveItem(EMarsItemType::SpareParts, 1))
		{
			Rover->SetWear(Sys, 0.02f);
			Note = FString::Printf(TEXT("%s OVERHAULED (-1 SPARE PARTS)"), *AMarsTrackedRover::SystemName(Sys));
		}
		else
		{
			// Field adjustment: tension / patch what you can without parts.
			Rover->SetWear(Sys, FMath::Max(Before - 0.25f, FMath::Min(Before, 0.25f)));
			Note = FString::Printf(TEXT("%s FIELD-ADJUSTED%s"), *AMarsTrackedRover::SystemName(Sys), Before > 0.25f ? TEXT(" - A SPARE PART WOULD FINISH THE JOB") : TEXT(""));
		}
	}
	else if (Sys == EMarsRoverSystem::Battery)
	{
		Rover->Service(Sys, 0.5f);
		Note = TEXT("BATTERY RECONDITIONED");
	}
	else
	{
		Rover->SetWear(Sys, 0.0f);
		Note = Sys == EMarsRoverSystem::Drill ? TEXT("NEW DRILL BIT FITTED") : TEXT("DAMPERS RECALIBRATED");
	}
	C->ShowNotification(FText::FromString(Note), 3.0f);
	if (UMarsAudioManager* Audio = C->GetAudioManager())
	{
		Audio->PlayRatchet();
		Audio->PlayUIBeep(1.2f);
	}
	UMarsNarrativeDirector::Report(this, TEXT("RoverServiced"));
	if (Before >= 0.5f)
	{
		if (UAriaSubsystem* Aria = GetWorld()->GetSubsystem<UAriaSubsystem>())
		{
			switch (Sys)
			{
			case EMarsRoverSystem::TreadL:
			case EMarsRoverSystem::TreadR: Aria->SayScripted(TEXT("Track's re-tensioned and the worn links are out. She'll run straight again.")); break;
			case EMarsRoverSystem::Suspension: Aria->SayScripted(TEXT("Dampers recalibrated. Your spine says thank you.")); break;
			case EMarsRoverSystem::Drill: Aria->SayScripted(TEXT("Fresh bit. She'll bite like new.")); break;
			case EMarsRoverSystem::Battery: Aria->SayScripted(TEXT("Recondition cycle done. We got most of the capacity back.")); break;
			case EMarsRoverSystem::Hull: Aria->SayScripted(TEXT("Plates patched and the cab seals re-seated. That leak's gone.")); break;
			}
		}
	}
	ShowReport(C);
}

void AMarsRoverServiceTerminal::DevService(AMarsCharacter* C, int32 System)
{
	AMarsTrackedRover* Rover = FindRover();
	if (C && Rover)
	{
		Selected = FMath::Clamp(System, 0, AMarsTrackedRover::NumSystems - 1);
		FinishService(C, Rover);
	}
}

void AMarsRoverServiceTerminal::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now - LastHold > 0.3)
	{
		Progress = FMath::Max(Progress - DeltaTime, 0.0f);
	}
	if (bPendingTap && Now - LastHold > 0.15 && Now - PressTime > 0.05)
	{
		bPendingTap = false;
		Selected = (Selected + 1) % AMarsTrackedRover::NumSystems;
		if (AMarsCharacter* C = TapBy.Get())
		{
			ShowReport(C);
			if (UMarsAudioManager* Audio = C->GetAudioManager())
			{
				Audio->PlayUIBeep(0.9f);
			}
		}
	}
	BarTimer -= DeltaTime;
	if (BarTimer > 0.0f)
	{
		return;
	}
	BarTimer = 0.25f;
	const AMarsTrackedRover* Rover = FindRover();
	for (int32 b = 0; b < Bars.Num(); ++b)
	{
		UStaticMeshComponent* B = Bars[b];
		if (!B)
		{
			continue;
		}
		const float Health = Rover ? 1.0f - Rover->GetWear(static_cast<EMarsRoverSystem>(b)) : 0.0f;
		B->SetRelativeScale3D(FVector(0.006f, FMath::Max(Health, 0.03f) * 0.4f, 0.045f));
		B->SetRelativeLocation(FVector(B->GetRelativeLocation().X, -12.0f + Health * 20.0f, B->GetRelativeLocation().Z));
		if (UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(B->GetMaterial(0)))
		{
			const bool bSel = b == Selected && Now - LastUse < 12.0;
			const FLinearColor Col = Health > 0.5f ? FLinearColor(0.2f, 1.0f, 0.35f) : (Health > 0.2f ? FLinearColor(1.0f, 0.55f, 0.08f) : FLinearColor(1.0f, 0.1f, 0.06f));
			MID->SetVectorParameterValue(TEXT("BaseColor"), Col);
			MID->SetVectorParameterValue(TEXT("EmissiveColor"), Col * (bSel && FMath::Frac(Now * 2.0) < 0.5 ? 5.0f : 2.5f));
		}
	}
}

FText AMarsRoverServiceTerminal::GetInteractionPrompt_Implementation(AMarsCharacter* C) const
{
	const AMarsTrackedRover* Rover = FindRover();
	if (!Rover)
	{
		return FText::FromString(TEXT("[E] RV-1 service terminal (park the rover on the bay)"));
	}
	const EMarsRoverSystem Sys = static_cast<EMarsRoverSystem>(Selected);
	if (Progress > 0.0f)
	{
		return FText::FromString(FString::Printf(TEXT("[Hold E] Servicing %s... %d %%"), *AMarsTrackedRover::SystemName(Sys), FMath::RoundToInt(Progress * 100.0f)));
	}
	return FText::FromString(FString::Printf(TEXT("[E] RV-1 service: readiness %d %%  -  %s %d %%  (tap E: next, hold E: service)"),
		FMath::RoundToInt(Rover->GetReadiness01() * 100.0f), *AMarsTrackedRover::SystemName(Sys), FMath::RoundToInt((1.0f - Rover->GetWear(Sys)) * 100.0f)));
}
