#include "Core/MarsHints.h"

#include "MarsSurvival.h"
#include "AI/AriaSubsystem.h"
#include "Core/MarsUserSettings.h"
#include "Player/MarsCharacter.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
	struct FMarsHintDef
	{
		const TCHAR* Tag;
		const TCHAR* Aria;
		const TCHAR* Hud;
	};

	// What A.R.I.A. says (in her own voice) and the short instruction on the HUD.
	const FMarsHintDef HintDefs[] =
	{
		{ TEXT("BreachShot"),
			TEXT("Okay. You just put a hole in my hull, and it's bleeding air. Here's what you do: welder, slot two. Aim right at the breach and hold fire until that whistle stops. Quick now."),
			TEXT("HINT // HULL BREACH: equip the welder (2), aim at the hole and hold fire until it seals. Pressure is dropping.") },
		{ TEXT("VentEnter"),
			TEXT("Welcome to maintenance duct M-1. It's tight in there, so crouch, that's C, and take it slow. The hatch buttons work from both sides, you won't get shut in."),
			TEXT("HINT // VENT SHAFT: crouch (C) to fit. The buttons beside each hatch open and close it from either side (E).") },
		{ TEXT("VentJammed"),
			TEXT("Hatch actuator's jammed. Don't fight the grille. Hold E on the button panel and work the manual release. With the torque wrench it goes a lot quicker."),
			TEXT("HINT // JAMMED HATCH: hold E at the hatch button panel (manual release). Carrying the torque wrench makes it faster.") },
		{ TEXT("VentAirflow"),
			TEXT("Airflow fault. The shaft fan stalled, so the hatch is holding itself open to let the duct breathe. Hold E on the panel to reset the fan breaker, then you're good."),
			TEXT("HINT // AIRFLOW FAULT: hold E at the hatch panel to reset the fan breaker. The hatch won't close until the fan runs.") },
		{ TEXT("VentDamaged"),
			TEXT("Well, you shot the hatch. The grille's bent and it's stuck where it is. Hold E on the panel to work it free. The torque wrench or the welder makes it quicker."),
			TEXT("HINT // DAMAGED HATCH: hold E at the panel to straighten the grille. A torque wrench or the welder speeds it up.") },
		{ TEXT("VentAmbush"),
			TEXT("Whatever you saw in that shaft, my sensors saw nothing. Your heart did, though. If it comes back, shoot it. It comes apart, and so does the fear."),
			TEXT("HINT // IN THE SHAFT: it is not real, but the shock is. Shoot it and it dissolves. Treat the infection at the Med-Bay to stop them.") },
		{ TEXT("Floor2Stairs"),
			TEXT("This stairwell goes up to the upper deck. That's where I live, more or less. Observation deck, my core, a garden with an actual sky over it. Come on up."),
			TEXT("HINT // UPPER DECK: the stairwell door is in junction J-4's north wall. The V-2 vent chute (small hatch in J-4, crouch with C) has a ladder too.") },
		{ TEXT("UpperDeck"),
			TEXT("Welcome upstairs. Observation deck's at the end with the big window, my core is the room that hums, the lounge is Okafor's old place, and the dome has the garden. The roof hatch is in my room, suit only."),
			TEXT("HINT // UPPER DECK: Observation Deck (scanner), A.R.I.A. Core (talk, intercept signals, roof hatch), Crew Lounge (logs, bunk), Upper Bio-Dome (oxygen garden).") },
		{ TEXT("Ladder"),
			TEXT("Ladder. Face the rungs, W to climb, S to go down, and keep pushing W at the top to step off. Coming down, just walk onto it and hold W. Three points of contact, like they taught you."),
			TEXT("HINT // LADDER: face the rungs and hold W to climb; S goes back. From the top, step on and hold W to climb down. Keep going at either end to step off. A/D lets go.") },
		{ TEXT("ObservationDeck"),
			TEXT("That's my favourite window. The scanner cycles weather, the next site on the horizon, and alerts. Find a site you like and hold the button, I'll put a beacon on it for the rover."),
			TEXT("HINT // OBSERVATION DECK: E cycles WEATHER / HORIZON / ALERTS. On HORIZON, hold E to mark the next site on your compass.") },
		{ TEXT("AriaCore"),
			TEXT("So. This is me. Not much to look at, I know, it's mostly fans. Press the panel and we can talk face to face. Hold it and I'll tune the deep-space band and listen for you."),
			TEXT("HINT // A.R.I.A. CORE: E to talk. Hold E to tune the receiver and intercept a transmission (once per Sol; needs the roof relay).") },
		{ TEXT("Intercept"),
			TEXT("That's what's out there on the band. Some of it's for us, most of it isn't. I'll listen again tomorrow, there's always something new by then."),
			TEXT("HINT // SIGNALS: one intercept per Sol. A damaged roof relay or a solar storm blacks the band out.") },
		{ TEXT("UpperGarden"),
			TEXT("This garden isn't decoration. Water the beds once a Sol and they put real oxygen into every module, and pull some CO2 out. Also it's nice. You're allowed nice."),
			TEXT("HINT // OXYGEN GARDEN: water it once per Sol (E) - station O2 up, CO2 down, stress down.") },
		{ TEXT("CrewLogs"),
			TEXT("Commander Okafor's personal log. She left it on. I never had the heart to wipe it. Read them in order if you can."),
			TEXT("HINT // LOGS: E reads the next entry. Five entries - they say more about Ares-III than the Directorate ever did.") },
		{ TEXT("RoofLocked"),
			TEXT("That hatch opens onto the roof, and the roof is Mars. Suit first, sweetheart. EVA Prep, then come back."),
			TEXT("HINT // ROOF HATCH: you need your suit on. It is never required to progress - the roof is for repairs.") },
		{ TEXT("RoofHatch"),
			TEXT("You're on the roof catwalk. Stay inside the rails. The weather mast, the relay panel and the solar tracker live up here, and storms like to break them. The hatch takes you back in."),
			TEXT("HINT // ROOF: hold E at a damaged instrument to repair it. E at the hatch to go back inside. Watch your suit O2.") },
		{ TEXT("RoofStorm"),
			TEXT("You're on the roof in a storm. Fix what you came to fix and get back inside. I'm counting the particles, and I don't like the number."),
			TEXT("HINT // STORM ON THE ROOF: work fast, keep an eye on your dose and suit O2, and get back in through the hatch.") },
		{ TEXT("RoofDamage"),
			TEXT("Something on the roof just broke. It's not urgent, but the station works better with it. When the weather calms down, suit up, take the hatch in my core and fix it."),
			TEXT("HINT // ROOF DAMAGE: the Observation Deck ALERTS page shows what is broken. Repair it from the roof (suit, roof hatch in the A.R.I.A. Core).") },
		{ TEXT("PhantomHit"),
			TEXT("Hey. That wasn't real. No wound, no blood. But your body believes it, and that adds up. Breathe, slow down, and get yourself to the Med-Bay when you can."),
			TEXT("HINT // PSYCHOSOMATIC SHOCK: hallucinations cannot wound you, but each shock stacks up. Treat your condition to stop them.") },
		{ TEXT("Radiation"),
			TEXT("That clicking is the dosimeter. You're in a radiation field. Walls between you and the source cut it down, so use them. Your suit shield soaks some up but it fills like a sponge. Amifostine before a long run helps."),
			TEXT("HINT // RADIATION: bulkheads between you and the source cut the dose. The suit SHIELD saturates (reset at the EVA rack). Amifostine halves the injury for hours.") },
		{ TEXT("Wreck"),
			TEXT("You're inside a wreck now. Everything in here is bent, dark and hot. Find the objective, hold E to work it free, and remember the way you came in. It might not be there on the way out."),
			TEXT("HINT // WRECK: hold E on the objective to take it. Crouch (C) through crawl trunks. There is always a second way out.") },
		{ TEXT("WreckCollapse"),
			TEXT("The way you came in is gone. Don't panic, there's always a second way out of a wreck. A crawl trunk or a hull break, close to where you're standing. Crouch, keep low, and follow the air to daylight."),
			TEXT("HINT // COLLAPSE: the entry corridor came down. The second exit is near the objective: a crawl trunk or hull break (crouch, C).") },
		{ TEXT("TightSpace"),
			TEXT("Hey. Breathe with me. Tight spaces wind you up, that's just your body being dramatic. Stop for a second. Slow breath in, slow breath out. Then keep going."),
			TEXT("HINT // TIGHT SPACE: the squeeze raises panic and narrows your view. Stand still for a few seconds to steady your breathing.") },
		{ TEXT("RoverService"),
			TEXT("This terminal reads every system on the rover. Tap to pick one, hold to fix it. Tracks and plating want spare parts for a full overhaul, everything else just wants your time. Long runs on a worn rover end badly."),
			TEXT("HINT // RV-1 SERVICE: park on the bay. Tap E to pick a subsystem, hold E to service it. Tracks and hull need SPARE PARTS for a full fix.") },
	};

	TSet<FName>& SessionHints()
	{
		static TSet<FName> Seen;
		return Seen;
	}

	bool PersistHints()
	{
		return !FParse::Param(FCommandLine::Get(), TEXT("NoHintSave"));
	}
}

bool MarsHints::HasSeen(FName Situation)
{
	if (SessionHints().Contains(Situation))
	{
		return true;
	}
	if (!PersistHints())
	{
		return false;
	}
	TArray<FString> Tags;
	FMarsUserSettings::Get().SeenHints.ParseIntoArray(Tags, TEXT(","));
	return Tags.Contains(Situation.ToString());
}

bool MarsHints::Trigger(const UObject* WorldContext, FName Situation, bool bSpeak)
{
	const FMarsHintDef* Def = nullptr;
	for (const FMarsHintDef& D : HintDefs)
	{
		if (Situation == D.Tag)
		{
			Def = &D;
			break;
		}
	}
	UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	if (!Def || !World || !World->IsGameWorld() || HasSeen(Situation))
	{
		return false;
	}
	SessionHints().Add(Situation);
	if (PersistHints())
	{
		FMarsUserSettings& Settings = FMarsUserSettings::Get();
		Settings.SeenHints += (Settings.SeenHints.IsEmpty() ? FString() : FString(TEXT(","))) + Situation.ToString();
		Settings.Save();
	}
	UAriaSubsystem* Aria = bSpeak ? World->GetSubsystem<UAriaSubsystem>() : nullptr;
	if (Aria)
	{
		Aria->SayHint(Def->Aria);
	}
	if (AMarsCharacter* Player = Cast<AMarsCharacter>(UGameplayStatics::GetPlayerPawn(World, 0)))
	{
		Player->ShowNotification(FText::FromString(Def->Hud), 8.0f);
	}
	UE_LOG(LogMarsSurvival, Log, TEXT("Hint given: %s"), *Situation.ToString());
	return true;
}

void MarsHints::ResetAll()
{
	SessionHints().Reset();
	FMarsUserSettings& Settings = FMarsUserSettings::Get();
	Settings.SeenHints.Reset();
	Settings.Save();
}
