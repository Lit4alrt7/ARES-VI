#include "Stations/MarsRecreationStations.h"

#include "Core/MarsGameMode.h"
#include "Core/MarsNarrativeDirector.h"
#include "UI/MarsMinigameWidget.h"
#include "World/MarsWateringCan.h"
#include "Items/MarsInventoryComponent.h"
#include "Player/MarsCharacter.h"
#include "Player/EVASuitComponent.h"
#include "Player/PlayerBiometricsComponent.h"
#include "Player/PlayerFatigueComponent.h"
#include "World/MarsEnvironmentSubsystem.h"
#include "Components/PointLightComponent.h"
#include "Engine/World.h"
#include "Misc/ConfigCacheIni.h"

namespace
{
	int32 CurrentSol(const UObject* Ctx)
	{
		const UMarsEnvironmentSubsystem* Env = Ctx && Ctx->GetWorld() ? Ctx->GetWorld()->GetSubsystem<UMarsEnvironmentSubsystem>() : nullptr;
		return Env ? Env->GetSolNumber() : 1;
	}

	void EaseStress(AMarsCharacter* C, float Panic, float Cortisol)
	{
		if (UPlayerBiometricsComponent* Bio = C ? C->GetBiometrics() : nullptr)
		{
			Bio->PanicLevel = FMath::Max(Bio->PanicLevel - Panic, 0.0f);
			Bio->CortisolNmolL = FMath::Max(Bio->CortisolNmolL - Cortisol, 250.0f);
			Bio->PsychosomaticTrauma = FMath::Max(Bio->PsychosomaticTrauma - Panic * 0.3f, 0.0f);
		}
	}
}

// ----------------------------------------------------------------------------
// Rec console
// ----------------------------------------------------------------------------

AMarsRecConsole::AMarsRecConsole()
{
	StationName = TEXT("REC CONSOLE");
	PropKind = EMarsPropKind::RecConsole;
	ConsoleSize = FVector(60.0f, 70.0f, 175.0f);
	ScreenOffset = FVector(30.0f, 0.0f, 168.0f);
	ScreenTextSize = 3.0f;
	ScreenGlow->SetLightColor(ScreenSpill(FLinearColor(0.2f, 0.85f, 1.0f)));
}

int32 AMarsRecConsole::GetHighScore()
{
	int32 Hi = 0;
	GConfig->GetInt(TEXT("ARES.RecConsole"), TEXT("HighScore"), Hi, GGameUserSettingsIni);
	return Hi;
}

void AMarsRecConsole::SubmitScore(int32 Score)
{
	if (Score > GetHighScore())
	{
		GConfig->SetInt(TEXT("ARES.RecConsole"), TEXT("HighScore"), Score, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
}

void AMarsRecConsole::Interact_Implementation(AMarsCharacter* C)
{
	if (!C)
	{
		return;
	}
	if (C->GetSuit() && C->GetSuit()->IsHelmetSealed())
	{
		C->ShowNotification(FText::FromString(TEXT("UNSEAL YOUR HELMET FIRST - YOU CAN'T SEE THE SCREEN THROUGH THE VISOR GLARE")), 3.0f);
		Beep(C, 0.7f);
		return;
	}
	Beep(C, 1.4f);
	if (AMarsGameMode* GM = GetWorld()->GetAuthGameMode<AMarsGameMode>())
	{
		GM->OpenRecConsole();
	}
}

FText AMarsRecConsole::GetInteractionPrompt_Implementation(AMarsCharacter* C) const
{
	if (C && C->GetSuit() && C->GetSuit()->IsHelmetSealed())
	{
		return FText::FromString(TEXT("Rec console - unseal your helmet first"));
	}
	return FText::FromString(TEXT("[E] Rec console - REGOLITH RUN / mail from Earth"));
}

FString AMarsRecConsole::GetScreenText() const
{
	return FString::Printf(TEXT("REGOLITH RUN\nHI %05d"), GetHighScore());
}

// ----------------------------------------------------------------------------
// Exercise rig
// ----------------------------------------------------------------------------

AMarsExerciseRig::AMarsExerciseRig()
{
	StationName = TEXT("EXERCISE RIG");
	PropKind = EMarsPropKind::ExerciseRig;
	ConsoleSize = FVector(200.0f, 90.0f, 195.0f);
	ScreenOffset = FVector(100.0f, 0.0f, 150.0f);
	ScreenTextSize = 3.0f;
	ScreenGlow->SetLightColor(ScreenSpill(FLinearColor(0.3f, 1.0f, 0.5f)));
}

bool AMarsExerciseRig::DoneToday() const
{
	return LastSol == CurrentSol(this);
}

void AMarsExerciseRig::Interact_Implementation(AMarsCharacter* C)
{
	if (!C)
	{
		return;
	}
	if (DoneToday())
	{
		C->ShowNotification(FText::FromString(TEXT("ALREADY TRAINED TODAY - MUSCLES NEED A SOL TO RECOVER")), 2.5f);
		Beep(C, 0.7f);
	}
	else if (C->GetSuit() && C->GetSuit()->IsSuitDonned())
	{
		C->ShowNotification(FText::FromString(TEXT("STOW THE EVA SUIT FIRST (EVA PREP RACK)")), 2.5f);
		Beep(C, 0.6f);
	}
	else if (AMarsGameMode* GM = GetWorld()->GetAuthGameMode<AMarsGameMode>())
	{
		// Step onto the treadmill: stride on the beat, set the belt, hold the cardio zone. Finishing logs the session.
		TWeakObjectPtr<AMarsExerciseRig> WeakThis(this);
		TWeakObjectPtr<AMarsCharacter> WeakC(C);
		GM->OpenMinigame(EMarsMinigame::Running, TEXT("TREADMILL  //  CARDIO CONDITIONING"), [WeakThis, WeakC](bool bSuccess)
		{
			if (bSuccess && WeakThis.IsValid() && WeakC.IsValid())
			{
				WeakThis->FinishWorkout(WeakC.Get());
			}
		});
	}
}

void AMarsExerciseRig::InteractHold_Implementation(AMarsCharacter* C, float DeltaSeconds)
{
	// The workout is the treadmill task now (press E).
}

void AMarsExerciseRig::FinishWorkout(AMarsCharacter* C)
{
	if (!C || DoneToday())
	{
		return;
	}
	Progress = 0.0f;
	LastSol = CurrentSol(this);
	EaseStress(C, 0.45f, 120.0f);
	if (UPlayerBiometricsComponent* Bio = C->GetBiometrics())
	{
		Bio->Hydration = FMath::Max(Bio->Hydration - 0.06f, 0.0f);
	}
	if (UPlayerFatigueComponent* Fatigue = C->GetFatigue())
	{
		Fatigue->Fatigue = FMath::Min(Fatigue->Fatigue + 0.06f, 1.0f);
	}
	if (UMarsEnvironmentSubsystem* Env = GetWorld()->GetSubsystem<UMarsEnvironmentSubsystem>())
	{
		Env->SkipHours(0.6f); // the rest of the 45-minute session
	}
	C->ShowNotification(FText::FromString(TEXT("WORKOUT LOGGED: 45 MIN TREADMILL + RESISTIVE SQUATS. BONE / MUSCLE LOSS COUNTERED. STRESS DOWN. DRINK SOMETHING.")), 5.0f);
	Beep(C, 1.8f);
	UMarsNarrativeDirector::Report(this, TEXT("Routine_Exercise"));
}

FText AMarsExerciseRig::GetInteractionPrompt_Implementation(AMarsCharacter* C) const
{
	if (DoneToday())
	{
		return FText::FromString(TEXT("Exercise rig - done for today"));
	}
	if (C && C->GetSuit() && C->GetSuit()->IsSuitDonned())
	{
		return FText::FromString(TEXT("Exercise rig - stow the EVA suit first (EVA Prep rack)"));
	}
	return FText::FromString(TEXT("[E] Strap into the treadmill and run (running task, once per Sol)"));
}

FString AMarsExerciseRig::GetScreenText() const
{
	if (DoneToday())
	{
		return TEXT("SESSION LOGGED\nSEE YOU TOMORROW");
	}
	return Progress > 0.0f ? FString::Printf(TEXT("SET %d / 5\nHR %d BPM"), FMath::Min(FMath::FloorToInt(Progress * 5.0f) + 1, 5), 95 + FMath::RoundToInt(Progress * 50.0f))
		: TEXT("DAILY PROTOCOL\n45 MIN - PENDING");
}

int32 AMarsExerciseRig::GetScreenStatus() const
{
	return DoneToday() ? 0 : 1;
}

// ----------------------------------------------------------------------------
// Hydroponics bay
// ----------------------------------------------------------------------------

AMarsHydroponicsBay::AMarsHydroponicsBay()
{
	StationName = TEXT("HYDROPONICS");
	PropKind = EMarsPropKind::HydroponicRack;
	ConsoleSize = FVector(180.0f, 70.0f, 210.0f);
	ScreenOffset = FVector(93.0f, 0.0f, 172.0f);
	ScreenTextSize = 2.6f;
	ScreenGlow->SetLightColor(ScreenSpill(FLinearColor(0.6f, 0.3f, 1.0f)));
}

bool AMarsHydroponicsBay::DoneToday() const
{
	return LastSol == CurrentSol(this);
}

void AMarsHydroponicsBay::Interact_Implementation(AMarsCharacter* C)
{
	if (C && DoneToday())
	{
		C->ShowNotification(FText::FromString(TEXT("NOTHING RIPE YET - THE NEXT TRAY MATURES TOMORROW")), 2.5f);
		Beep(C, 0.7f);
		return;
	}
	if (AMarsGameMode* GM = C ? GetWorld()->GetAuthGameMode<AMarsGameMode>() : nullptr)
	{
		// Pick up the watering can and tend the flower tier, then harvest.
		AMarsWateringCan* Can = AMarsWateringCan::FindNear(this, 700.0f);
		if (Can)
		{
			Can->TakeInHand(C);
		}
		TWeakObjectPtr<AMarsHydroponicsBay> WeakThis(this);
		TWeakObjectPtr<AMarsCharacter> WeakC(C);
		TWeakObjectPtr<AMarsWateringCan> WeakCan(Can);
		GM->OpenMinigame(EMarsMinigame::Watering, TEXT("BIO-DOME  //  WATER THE FLOWERS"), [WeakThis, WeakC, WeakCan](bool bSuccess)
		{
			if (AMarsWateringCan* Held = WeakCan.Get())
			{
				Held->PutBack();
			}
			if (bSuccess && WeakThis.IsValid() && WeakC.IsValid())
			{
				WeakThis->FinishHarvest(WeakC.Get());
			}
		});
		if (UMarsMinigameWidget* Task = GM->GetMinigame())
		{
			Task->SetHeldCan(Can);
		}
		else if (Can)
		{
			Can->PutBack();   // the task did not open (another panel was up)
		}
	}
}

void AMarsHydroponicsBay::InteractHold_Implementation(AMarsCharacter* C, float DeltaSeconds)
{
	// Tending is the watering task now (press E).
}

void AMarsHydroponicsBay::FinishHarvest(AMarsCharacter* C)
{
	if (!C || DoneToday())
	{
		return;
	}
	Progress = 0.0f;
	LastSol = CurrentSol(this);
	EaseStress(C, 0.3f, 60.0f);
	if (UMarsInventoryComponent* Inv = C->GetInventory())
	{
		Inv->AddItem(EMarsItemType::FoodRation, 1);
	}
	C->ShowNotification(FText::FromString(TEXT("FLOWERS WATERED, NUTRIENT FILM CHECKED. HARVESTED: BUTTERHEAD LETTUCE + BASIL (+1 FOOD). IT SMELLS LIKE EARTH.")), 5.0f);
	Beep(C, 1.6f);
	UMarsNarrativeDirector::Report(this, TEXT("Routine_Hydro"));
}

FText AMarsHydroponicsBay::GetInteractionPrompt_Implementation(AMarsCharacter* C) const
{
	if (DoneToday())
	{
		return FText::FromString(TEXT("Hydroponics - harvested today"));
	}
	return FText::FromString(TEXT("[E] Take the watering can: water the flowers and harvest (task)"));
}

FString AMarsHydroponicsBay::GetScreenText() const
{
	return DoneToday() ? TEXT("TRAY B HARVESTED\nNEXT: SOL+1") : TEXT("TRAY B READY\npH 5.9  EC 1.6");
}

int32 AMarsHydroponicsBay::GetScreenStatus() const
{
	return DoneToday() ? 0 : 1;
}
