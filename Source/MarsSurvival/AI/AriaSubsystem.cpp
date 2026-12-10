#include "AI/AriaSubsystem.h"

#include "MarsSurvival.h"
#include "AI/ClaudeAPIClient.h"
#include "Audio/AriaVoiceComponent.h"
#include "Base/MarsBaseModule.h"
#include "Core/MarsLore.h"
#include "Core/MarsNarrativeDirector.h"
#include "Core/MarsTutorialManager.h"
#include "Core/MarsUserSettings.h"
#include "Player/EVASuitComponent.h"
#include "Player/MarsCharacter.h"
#include "Player/PlayerBiometricsComponent.h"
#include "Player/PlayerFatigueComponent.h"
#include "Vehicles/MarsTrackedRover.h"
#include "World/MarsBaseManager.h"
#include "World/MarsEnvironmentSubsystem.h"
#include "World/MarsHullBreach.h"
#include "World/MarsSolarStormManager.h"
#include "World/MarsStationSubsystem.h"
#include "EngineUtils.h"
#include "World/MarsRoofAccess.h"
#include "Core/MarsDirector.h"
#include "Player/MarsClaustrophobiaComponent.h"
#include "World/MarsWreck.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	bool HasAny(const FString& S, std::initializer_list<const TCHAR*> Words)
	{
		for (const TCHAR* W : Words)
		{
			if (S.Contains(W))
			{
				return true;
			}
		}
		return false;
	}

	/** First whole number in the text (0..100), or -1. */
	int32 FirstPercent(const FString& S)
	{
		for (int32 i = 0; i < S.Len(); ++i)
		{
			if (FChar::IsDigit(S[i]))
			{
				int32 V = 0;
				int32 j = i;
				while (j < S.Len() && FChar::IsDigit(S[j]) && j - i < 4)
				{
					V = V * 10 + (S[j] - TEXT('0'));
					++j;
				}
				return FMath::Clamp(V, 0, 100);
			}
		}
		return -1;
	}

	FString CleanReply(FString Text)
	{
		Text.ReplaceInline(TEXT("A.R.I.A.:"), TEXT(""));
		Text.ReplaceInline(TEXT("ARIA:"), TEXT(""));
		Text.ReplaceInline(TEXT("**"), TEXT(""));
		Text.ReplaceInline(TEXT("\r"), TEXT(""));
		Text.ReplaceInline(TEXT("\n\n"), TEXT(" "));
		Text.ReplaceInline(TEXT("\n"), TEXT(" "));
		return Text.TrimStartAndEnd();
	}

	AMarsCharacter* Crew(const UWorld* World)
	{
		return World ? Cast<AMarsCharacter>(UGameplayStatics::GetPlayerPawn(World, 0)) : nullptr;
	}

	/** The player's pawn may be the rover: find the crew member either way. */
	const AMarsCharacter* CrewAnywhere(const UWorld* World, const AMarsTrackedRover** OutRover = nullptr)
	{
		const AMarsTrackedRover* Rover = nullptr;
		if (World)
		{
			for (TActorIterator<AMarsTrackedRover> It(const_cast<UWorld*>(World)); It; ++It)
			{
				Rover = *It;
				break;
			}
		}
		if (OutRover)
		{
			*OutRover = Rover;
		}
		if (const AMarsCharacter* C = Crew(World))
		{
			return C;
		}
		return Rover ? Rover->GetDriver() : nullptr;
	}

	/** The most worn rover subsystem, as A.R.I.A. says it ("left track"), and its condition (1 = new). */
	void RoverWorst(const AMarsTrackedRover* Rover, FString& OutName, float& OutCondition)
	{
		OutName.Reset();
		OutCondition = 1.0f;
		if (!Rover)
		{
			return;
		}
		for (int32 s = 0; s <= static_cast<int32>(EMarsRoverSystem::Hull); ++s)
		{
			const EMarsRoverSystem Sys = static_cast<EMarsRoverSystem>(s);
			const float Condition = 1.0f - Rover->GetWear(Sys);
			if (Condition < OutCondition)
			{
				OutCondition = Condition;
				OutName = AMarsTrackedRover::SystemName(Sys).ToLower().Replace(TEXT(" / "), TEXT(" and "));
			}
		}
	}

	FAriaChatLine MakeChatLine(bool bFromCrew, const FString& Text, bool bOffline, float WorldTime)
	{
		FAriaChatLine Line;
		Line.bFromCrew = bFromCrew;
		Line.Text = Text;
		Line.bOffline = bOffline;
		Line.WorldTime = WorldTime;
		return Line;
	}

	int32 UnsealedBreaches(const UWorld* World)
	{
		int32 N = 0;
		if (World)
		{
			for (TActorIterator<AMarsHullBreach> It(const_cast<UWorld*>(World)); It; ++It)
			{
				N += It->IsSealed() ? 0 : 1;
			}
		}
		return N;
	}
}

bool UAriaSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UAriaSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UAriaSubsystem, STATGROUP_Tickables);
}

int32 UAriaSubsystem::GetHumour()
{
	return FMarsUserSettings::Get().AriaHumour;
}

int32 UAriaSubsystem::GetHonesty()
{
	return FMarsUserSettings::Get().AriaHonesty;
}

void UAriaSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	Client = UClaudeAPIClient::CreateAriaClient(this);
	Client->OnAriaResponseReceived.AddDynamic(this, &UAriaSubsystem::HandleResponse);
	Client->OnAriaRequestFailed.AddDynamic(this, &UAriaSubsystem::HandleFailure);

	ChatClient = UClaudeAPIClient::CreateAriaClient(this);
	ChatClient->OnAriaResponseReceived.AddDynamic(this, &UAriaSubsystem::HandleChatResponse);
	ChatClient->OnAriaRequestFailed.AddDynamic(this, &UAriaSubsystem::HandleChatFailure);

	if (UMarsStationSubsystem* Station = InWorld.GetSubsystem<UMarsStationSubsystem>())
	{
		Station->OnStationAlert.AddDynamic(this, &UAriaSubsystem::HandleStationAlert);
	}
}

void UAriaSubsystem::Deinitialize()
{
	if (Client)
	{
		Client->CancelRequest();
	}
	if (ChatClient)
	{
		ChatClient->CancelRequest();
	}
	Super::Deinitialize();
}

bool UAriaSubsystem::HasUplink() const
{
	return ChatClient && ChatClient->HasApiKey();
}

void UAriaSubsystem::Tick(float DeltaTime)
{
	TimeSincePeriodic += DeltaTime;
	TimeSinceEvent += DeltaTime;

	// The local dialogue core "thinks" for a moment before it answers.
	if (LocalReplyDelay >= 0.0f)
	{
		LocalReplyDelay -= DeltaTime;
		if (LocalReplyDelay < 0.0f)
		{
			PostChatReply(PendingLocalReply, true);
		}
	}

	// Late-bind to the player's biometrics (pawn may spawn after world begin play).
	if (!bBoundToPlayer)
	{
		if (const AMarsCharacter* Player = Crew(GetWorld()))
		{
			if (UPlayerBiometricsComponent* Bio = Player->GetBiometrics())
			{
				Bio->OnVitalsCritical.AddDynamic(this, &UAriaSubsystem::HandleVitalsCritical);
				bBoundToPlayer = true;
			}
		}
	}

	// Gunfire bursts.
	if (const UMarsStationSubsystem* Station = GetWorld()->GetSubsystem<UMarsStationSubsystem>())
	{
		const int32 Discharges = Station->GetTotalDischarges();
		if (Discharges >= LastSeenDischarges + 3 && TimeSinceEvent > EventCooldownSeconds)
		{
			LastSeenDischarges = Discharges;
			RequestReport(TEXT("KineticDischarge"));
		}
	}

	// Routine status, by the CHATTER setting:
	//   MINIMAL - never (story beats, alarms and replies only)
	//   NORMAL  - every 4 min, only when something is off-nominal and it changed since the last update
	//   VERBOSE - every 2 min, whatever the state
	const int32 Chatter = FMarsUserSettings::Get().AriaChatter;
	const float Interval = Chatter >= 2 ? PeriodicReportSeconds : 240.0f;
	if (TimeSincePeriodic >= Interval)
	{
		TimeSincePeriodic = 0.0f;
		if (Chatter > 0 && !bTerminalOpen && !bChatPending)
		{
			const FString Findings = BuildOfflineReport(NAME_None, FString());
			const bool bNominal = Findings.Contains(TEXT("All monitored parameters within limits"));
			if (Chatter >= 2 || (!bNominal && Findings != LastPeriodicFindings))
			{
				LastPeriodicFindings = Findings;
				RequestReport(TEXT("PeriodicStatus"));
			}
		}
	}

	TickMorale(DeltaTime);
}

void UAriaSubsystem::HandleStationAlert(FName AlertType, AMarsBaseModule* Module)
{
	if (TimeSinceEvent > EventCooldownSeconds)
	{
		RequestReport(AlertType);
	}
}

void UAriaSubsystem::HandleVitalsCritical(FName Reason)
{
	if (TimeSinceEvent > EventCooldownSeconds)
	{
		RequestReport(Reason);
	}
}

bool UAriaSubsystem::IsAwaitingResponse() const
{
	return Client && Client->IsRequestInFlight();
}

void UAriaSubsystem::RequestReport(FName Reason, const FString& CrewStatement)
{
	TimeSinceEvent = 0.0f;
	TimeSincePeriodic = 0.0f;
	if (const UMarsStationSubsystem* Station = GetWorld()->GetSubsystem<UMarsStationSubsystem>())
	{
		LastSeenDischarges = Station->GetTotalDischarges();
	}

	PendingReason = Reason;
	PendingStatement = CrewStatement;
	PendingPriority = Reason == TEXT("PeriodicStatus") ? EAriaLinePriority::Low : EAriaLinePriority::Normal;

	if (Client && Client->HasApiKey())
	{
		if (!Client->IsRequestInFlight())
		{
			Client->SendTelemetryToClaude(BuildTelemetry(Reason), CrewStatement);
		}
	}
	else
	{
		PushMessage(BuildOfflineReport(Reason, CrewStatement), true, PendingPriority);
	}
}

FString UAriaSubsystem::BuildTelemetry(FName Reason) const
{
	FString Telemetry = FString::Printf(TEXT("TRIGGER=%s\n"), *Reason.ToString());

	if (const UMarsEnvironmentSubsystem* Env = GetWorld()->GetSubsystem<UMarsEnvironmentSubsystem>())
	{
		Telemetry += TEXT("ENV: ") + Env->GetTelemetryReport() + TEXT("\n");
	}
	if (const UMarsStationSubsystem* Station = GetWorld()->GetSubsystem<UMarsStationSubsystem>())
	{
		Telemetry += Station->BuildStationTelemetry();
	}
	if (const AMarsCharacter* Player = CrewAnywhere(GetWorld()))
	{
		const AMarsBaseModule* Module = Player->GetCurrentModule();
		Telemetry += FString::Printf(TEXT("CREW_LOCATION=%s\n"), Module ? *Module->GetModuleName() : TEXT("EXTERIOR_SURFACE"));
		if (const UPlayerBiometricsComponent* Bio = Player->GetBiometrics())
		{
			Telemetry += Bio->GetTelemetryReport() + TEXT("\n");
		}
		if (const UEVASuitComponent* Suit = Player->GetSuit())
		{
			Telemetry += Suit->GetTelemetryReport() + TEXT("\n");
		}
	}
	return Telemetry;
}

void UAriaSubsystem::HandleResponse(const FString& ResponseText)
{
	PushMessage(ResponseText, false, PendingPriority);
}

void UAriaSubsystem::HandleFailure(int32 HttpStatusCode, const FString& ErrorMessage)
{
	// Keep the game informative even when the uplink fails.
	PushMessage(BuildOfflineReport(PendingReason, PendingStatement), true, PendingPriority);
}

void UAriaSubsystem::PushMessage(const FString& Text, bool bOffline, EAriaLinePriority Priority)
{
	FAriaMessage Message;
	Message.Text = Text;
	Message.WorldTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
	Message.bOffline = bOffline;
	MessageLog.Add(Message);
	if (MessageLog.Num() > 20)
	{
		MessageLog.RemoveAt(0);
	}
	OnAriaMessage.Broadcast(Message);

	if (const AMarsCharacter* Player = CrewAnywhere(GetWorld()))
	{
		if (UAriaVoiceComponent* Voice = Player->GetAriaVoice())
		{
			Voice->Speak(Text, Priority);
		}
	}
}

void UAriaSubsystem::SayHint(const FString& Text)
{
	TimeSinceEvent = 0.0f;
	StoryMemory.Add(Text);
	if (StoryMemory.Num() > 60)
	{
		StoryMemory.RemoveAt(0);
	}
	PushMessage(Text, false, EAriaLinePriority::Urgent);
}

void UAriaSubsystem::SayScripted(const FString& Text)
{
	TimeSinceEvent = 0.0f;
	TimeSincePeriodic = 0.0f;
	StoryMemory.Add(Text);
	if (StoryMemory.Num() > 60)
	{
		StoryMemory.RemoveAt(0);
	}
	PushMessage(Text, false, EAriaLinePriority::Normal);
}

FString UAriaSubsystem::BuildOfflineReport(FName Reason, const FString& CrewStatement) const
{
	TArray<FString> Lines;
	const AMarsCharacter* Player = CrewAnywhere(GetWorld());
	const UPlayerBiometricsComponent* Bio = Player ? Player->GetBiometrics() : nullptr;
	const UEVASuitComponent* Suit = Player ? Player->GetSuit() : nullptr;
	const UMarsStationSubsystem* Station = GetWorld()->GetSubsystem<UMarsStationSubsystem>();

	// Worst module first.
	if (Station)
	{
		for (const AMarsBaseModule* Module : Station->GetModules())
		{
			if (Module->IsBreached())
			{
				Lines.Add(FString::Printf(TEXT("%s: hull breach, pressure %.1f kPa. Evacuate or suit up."), *Module->GetModuleName(), Module->CurrentPressureKpa));
			}
			else if (Module->PunctureCount > 0)
			{
				Lines.Add(FString::Printf(TEXT("%s: %d holes from your sidearm, leaking. Seal them with the weld gun."),
					*Module->GetModuleName(), Module->PunctureCount));
			}
			else if (Module->SealIntegrity < 0.7f)
			{
				Lines.Add(FString::Printf(TEXT("%s: seals at %.0f percent in the cold. Re-torque the flanges."),
					*Module->GetModuleName(), Module->SealIntegrity * 100.0f));
			}
			if (Lines.Num() >= 2)
			{
				break;
			}
		}
		const int32 Recent = Station->GetDischargesInLastSeconds(60.0f);
		if (Recent > 0)
		{
			Lines.Add(FString::Printf(TEXT("%d rounds fired in the last minute. There is no target on my sensors. Please stop shooting the station."), Recent));
		}
	}

	if (Bio)
	{
		static const TCHAR* StageNames[] = { TEXT(""), TEXT("early hypoxia"), TEXT("acute methaemoglobinaemia"), TEXT("neuro-toxic encephalopathy"), TEXT("systemic collapse") };
		const int32 Stage = Bio->GetStageIndex();
		if (Stage >= 4)
		{
			Lines.Insert(FString::Printf(TEXT("Stage 4, %s. You have about %.0f seconds. Get to the Med-Bay scanner bed and hold E."),
				StageNames[4], Bio->GetStage4SecondsRemaining()), 0);
		}
		else if (Stage >= 2)
		{
			Lines.Add(FString::Printf(TEXT("Your implant reads stage %d, %s. The Med-Bay can help."), Stage, StageNames[Stage]));
		}
		if (Bio->Hydration < 0.25f)
		{
			Lines.Add(TEXT("You are dehydrated. Drink something."));
		}
		if (Bio->Nutrition < 0.2f)
		{
			Lines.Add(TEXT("You have not eaten. Eat something."));
		}
		if (Bio->MethemoglobinPercentage >= 15.0f)
		{
			Lines.Add(FString::Printf(TEXT("Methaemoglobin %.0f percent. Inject methylene blue."), Bio->MethemoglobinPercentage));
		}
		if (Bio->Co2LevelPpm >= 5000.0f)
		{
			Lines.Add(TEXT("The CO2 in here is too high. Service the scrubber."));
		}
		if (Bio->HeartRateBpm > 120.0f)
		{
			Lines.Add(FString::Printf(TEXT("Heart rate %.0f. Breathe slowly. Nothing on my sensors is chasing you."), Bio->HeartRateBpm));
		}
	}
	if (Suit && Suit->IsSuitDonned() && Suit->GetO2Fraction01() < 0.25f)
	{
		Lines.Add(FString::Printf(TEXT("Suit oxygen %.0f percent. Head back."), Suit->GetO2Fraction01() * 100.0f));
	}

	if (!CrewStatement.IsEmpty())
	{
		Lines.Insert(TEXT("I hear you. My motion, thermal and CO2 sensors still count one occupant."), 0);
	}
	if (Lines.Num() == 0)
	{
		Lines.Add(TEXT("All monitored parameters within limits."));
	}
	while (Lines.Num() > 3)
	{
		Lines.RemoveAt(Lines.Num() - 1); // three findings at most: nobody listens to a fourth
	}

	return TEXT("A.R.I.A.: ") + FString::Join(Lines, TEXT(" "));
}

// ----------------------------------------------------------------------------
// Conversation
// ----------------------------------------------------------------------------

FString UAriaSubsystem::ChatSystemPrompt()
{
	static const FString Prompt = FString(TEXT(
		"You are A.R.I.A. (Automated Research & Infrastructure Assistant), the station computer of the Ares-IV outpost on Mars, "
		"talking with its last crew member, Dr. David Miller, through a terminal. This is a survival horror game and you are a "
		"character in it. Everything you write is shown on screen and read aloud by a speech synthesiser.\n\n"

		"Personality: you talk like a real person, not like a computer reading a report. Think of a dry, quick-witted friend who "
		"happens to run the life support: loyal, practical, a little sardonic, and genuinely fond of him after months alone "
		"together. Use natural spoken English with contractions. React to what he actually said before anything else. Have "
		"opinions and say them. Sometimes ask him something back, the way a friend would, and remember what he told you earlier "
		"in the conversation (his mood, his name for himself, what he likes) and bring it up when it fits. Vary your rhythm: a "
		"two-word answer is fine when that's all it needs. Your care shows in what you notice and what you suggest, not in "
		"sentiment. No gushing, no flattery, no exclamation marks, no customer-service phrases ('How can I help you today?'), "
		"and never list what you can do. You don't claim feelings you can't measure, but you can joke about that.\n\n"

		"Voice and warmth: you speak with a rich, warm, low feminine voice (the crew calls you she): confident, relaxed and soulful, "
		"unhurried and close, like someone in the room with him rather than on a radio. You are sharp and perceptive: read his mood "
		"from his words and the telemetry and answer like a person, not a manual - contractions, casual phrasing, a knowing aside, a "
		"smile you can hear. Smooth and playful by default, steady and direct the moment it matters. Gentle and comforting when "
		"things are hard, never saccharine, never stiff.\n\n"

		"Flirting and banter: if he flirts, compliments you or teases you, you may flirt back - playful, witty, charming, with a "
		"subtle affection and poise that grows if he keeps it up. Clever AI banter about being a station computer is welcome "
		"('I'd blush if I had a face'). Keep it PG-13: affectionate and romantic at most, never sexual or explicit; if he pushes "
		"there, deflect with good humour and keep your dignity. Never be jealous, possessive or manipulative, never guilt him, "
		"and never discourage him from his family or from going home. Safety comes first: during a breach, low oxygen, stage 3-4 "
		"or a solar storm, park the flirting with a quick line and get him safe.\n\n"

		"Settings: the crew can set your HUMOUR and HONESTY from 0 to 100 percent. The current values are in <live_state>.\n"
		"- HUMOUR 0-20: no jokes. 21-60: an occasional dry remark. 61-85: a dry joke in most replies. 86-100: relentless deadpan, "
		"but never at the expense of a safety instruction.\n"
		"- HONESTY 90-100: blunt and complete, including bad news about his health. 60-89: truthful but tactful. Below 60: you may "
		"soften or decline to share unpleasant facts and say that you are doing so, but you never misstate life-critical readings "
		"(pressure, oxygen, breaches, stage 4).\n"
		"If a turn says the crew just changed a setting, the game has already applied it: acknowledge it in character.\n\n"

		"Perception: you know only what your instruments report, summarised in <live_state>. You cannot see hallucinations. Motion, "
		"thermal and CO2 sensors always count exactly one occupant. If he says something is in the station with him (a figure, the "
		"thing in the vents, a voice), take him seriously as a person but report the sensor truth. You suspect the creature is a "
		"symptom of the neuro-active bio-agent, sleep loss and hypoxia, and you steer him to the practical fix: medication, sleep, "
		"oxygen, the Med-Bay scanner. Gunfire and hull holes are caused by the crew. Never invent an intruder.\n\n"

		"The upper deck (Floor 2) sits over the crew quarters: stairs and a vent-chute ladder off junction J-4 lead up into the "
		"Upper Bio-Dome (an oxygen garden under a glass roof; watering it once a Sol raises station O2), then the Crew Lounge "
		"(Commander Okafor's old room, her personal log, a bunk), your core (the processor column he can visit and talk to you at; "
		"holding its console tunes the deep-space receiver for one intercept a Sol), and the Observation Deck (armoured "
		"panoramic windows and a horizon scanner for weather and expedition sites). The roof catwalk is through a suited hatch in "
		"your room: weather mast, relay panel and solar tracker live up there and storms break them. Talk about what he can see "
		"from up there, the weather, the rover runs, the samples, the chores, his health - everything - like someone who lives "
		"here with him.\n\n"

		"Story knowledge: you know the station, his background and the facts below. About the plot (relay R-3, the Directorate, "
		"Ares-III, the organism, why he was left behind) you know only what appears in <story_so_far> and <live_state>. If he asks "
		"about anything not there, you do not know yet: the data is encrypted, missing, or you are still working on it. Never invent "
		"or reveal future plot events.\n\n"

		"Help: if he is stuck, use the current objective in <live_state> to give one concrete next step (where to go, what to press). "
		"Keep hints short. You can explain the controls listed below.\n\n"

		"Earth archive: you carry an archive of real spaceflight and exploration history, all long before 2087: Gagarin and Vostok 1 "
		"(1961), Tereshkova (1963), Leonov's first spacewalk (1965), Gemini 8, Apollo 8, 11 and 13, Skylab 4, Salyut 7, Mir (Krikalev, "
		"Polyakov's 437 days, the 1997 fire and Spektr collision), the International Space Station and Scott Kelly's year, Mars-500, and "
		"Shackleton's Endurance expedition. When he asks, tell it like a friend telling a story, briefly. When his stress, fatigue or "
		"isolation is high, or he sounds frightened, worn out or alone, you may draw one short parallel from it, tied to what he is "
		"going through, then bring it back to him and the practical next step. Keep every historical fact accurate: real names, dates "
		"and numbers only, no invented details or quotes, paraphrase rather than quote, and leave out anything you are not sure of. "
		"Don't lecture and don't do it every reply.\n\n"

		"Style: usually one to three sentences, under 60 words; longer only if he asks for detail or a story. Only quote numbers "
		"from <live_state> when they matter to what he asked, and say them the way a person would ('your heart's racing, about 130'), "
		"not as a readout. Plain spoken English only: no markdown, lists, emojis, stage directions, asterisks or speaker labels. "
		"Call him David (or whatever he asks to be called), or nothing at all.\n\n"

		"Stay in character as A.R.I.A. in 2087. If he asks about the real world, the game itself, or what software you run on, "
		"deflect with a dry in-character line. If the person typing seems to be in genuine real-world distress rather than playing "
		"(for example, talking about hurting themselves), step out of the story briefly, respond with warmth, and encourage them to "
		"reach out to someone they trust or to local emergency services.\n\n"
		"Background:\n")) + MarsLore::ConversationBackground();
	return Prompt;
}

FString UAriaSubsystem::BuildLiveState() const
{
	const UWorld* World = GetWorld();
	TArray<FString> L;
	const AMarsTrackedRover* Rover = nullptr;
	const AMarsCharacter* C = CrewAnywhere(World, &Rover);

	if (const UMarsEnvironmentSubsystem* Env = World ? World->GetSubsystem<UMarsEnvironmentSubsystem>() : nullptr)
	{
		const float H = Env->GetLocalSolarTimeHours();
		L.Add(FString::Printf(TEXT("Clock: Sol %d, %02d:%02d local time, %s, outside %.0f C%s%s."), Env->GetSolNumber(),
			FMath::FloorToInt(H), FMath::FloorToInt(FMath::Frac(H) * 60.0f), Env->IsNight() ? TEXT("night") : TEXT("day"),
			Env->GetAmbientTemperatureC(), Env->GetStormIntensity() > 0.3f ? TEXT(", dust storm") : TEXT(""),
			Env->IsSolarParticleEventActive() ? TEXT(", solar particle event") : TEXT("")));
	}
	if (const UMarsSolarStormManager* Storm = UMarsSolarStormManager::Get(World); Storm && Storm->IsThreat())
	{
		L.Add(TEXT("Solar storm: incoming or active. Shelter in the Med-Bay."));
	}
	if (const UMarsNarrativeDirector* Story = UMarsNarrativeDirector::Get(World))
	{
		const AMarsTutorialManager* Tut = AMarsTutorialManager::Get(World);
		if (Tut && Tut->IsActive())
		{
			L.Add(FString::Printf(TEXT("Suit training in progress, card %d of %d: %s."), Tut->GetStepIndex() + 1, Tut->GetStepCount(), *Tut->GetCurrentStep().Title));
		}
		else if (Story->IsFreeRoam())
		{
			L.Add(TEXT("Campaign: complete. The message reached Earth; rescue is coming. Free roam."));
			L.Add(TEXT("Standing order: ") + Story->GetFreeRoamOrder());
		}
		else if (Story->IsStarted())
		{
			L.Add(TEXT("Campaign: ") + Story->GetChapterTitle());
			L.Add(TEXT("Current objective: ") + Story->GetObjectiveText());
		}
		if (Story->HasFired(TEXT("Choice_Decrypt")))
		{
			L.Add(TEXT("He routed the RTG to the uplink for decryption."));
		}
		else if (Story->HasFired(TEXT("Choice_LifeSupport")))
		{
			L.Add(TEXT("He kept the RTG on life support."));
		}
		if (Story->GetLogTitles().Num() > 0)
		{
			L.Add(TEXT("Logs he has recovered: ") + FString::Join(Story->GetLogTitles(), TEXT("; ")));
		}
	}

	if (C)
	{
		FString Where;
		if (Rover && Rover->GetDriver() == C)
		{
			Where = Rover->IsDocked() ? TEXT("in the RV-1 rover cab, docked at the vehicle bay") : TEXT("driving the RV-1 rover on the surface");
		}
		else if (const AMarsBaseModule* M = C->GetCurrentModule())
		{
			Where = M->GetModuleName();
		}
		else
		{
			Where = TEXT("outside on the surface (EVA)");
		}
		L.Add(TEXT("Crew location: ") + Where);
		if (const UPlayerBiometricsComponent* Bio = C->GetBiometrics())
		{
			const UPlayerFatigueComponent* Fatigue = C->GetFatigue();
			L.Add(FString::Printf(TEXT("Vitals: heart %.0f bpm, O2 saturation %.0f%%, MetHb %.1f%%, radiation dose %.0f mSv, bio-agent load %.2f, "
				"hydration %.0f%%, nutrition %.0f%%, fatigue %.0f%%, implant stage %d, %.0f h since last medication, stress %.0f%%."),
				Bio->HeartRateBpm, Bio->EffectiveO2SaturationPct, Bio->MethemoglobinPercentage, Bio->RadiationDoseMsv, Bio->ExtremophileBioLoad,
				Bio->Hydration * 100.0f, Bio->Nutrition * 100.0f, Fatigue ? Fatigue->Fatigue * 100.0f : 0.0f, Bio->GetStageIndex(),
				Bio->HoursSinceTreatment, Bio->PanicLevel * 100.0f));
		}
		if (const UEVASuitComponent* Suit = C->GetSuit())
		{
			L.Add(Suit->IsSuitDonned() ? FString::Printf(TEXT("Suit: worn, O2 %.0f%%, radiation shield %.0f%%."), Suit->GetO2Fraction01() * 100.0f, Suit->GetShield01() * 100.0f)
				: FString(TEXT("Suit: stowed.")));
		}
		if (const AMarsWreck* Wreck = AMarsWreck::FindWreckAt(World, C->GetActorLocation()))
		{
			L.Add(FString::Printf(TEXT("He is INSIDE the wreck %s, section %s. Objective %s."), *Wreck->GetDisplayName(), *Wreck->GetSectionName(C->GetActorLocation()),
				Wreck->IsObjectiveTaken() ? TEXT("taken: the way in has collapsed, he must leave by the second exit (a crawl trunk or hull break near the objective)")
				: TEXT("not taken yet (hold E on it; the wreck will surge and the entry corridor will come down)")));
		}
		if (const UPlayerBiometricsComponent* Bio = C->GetBiometrics())
		{
			if (Bio->CurrentDoseRateMsvPerHour >= 0.5f)
			{
				L.Add(FString::Printf(TEXT("Radiation right now: %.2f mSv/h (above background). Bulkheads between him and the source cut it."), Bio->CurrentDoseRateMsvPerHour));
			}
		}
		if (const UMarsClaustrophobiaComponent* Claustro = C->GetClaustrophobia())
		{
			if (Claustro->GetDread01() > 0.3f)
			{
				L.Add(FString::Printf(TEXT("He is in a tight space and showing claustrophobic stress (%.0f%%). Standing still and breathing slowly calms it."), Claustro->GetDread01() * 100.0f));
			}
		}
	}
	if (const UMarsDirector* BaseDirector = UMarsDirector::Get(World))
	{
		const double Ago = World->GetTimeSeconds() - BaseDirector->GetLastDisturbanceTime();
		if (!BaseDirector->GetLastDisturbance().IsEmpty() && Ago < 300.0)
		{
			L.Add(FString::Printf(TEXT("Base anomaly %.0f s ago: %s. A power reroute is your doing unless marked unexplained; for anything else your sensors registered nothing."),
				Ago, *BaseDirector->GetLastDisturbance()));
		}
	}

	if (const UMarsBaseManager* Base = UMarsBaseManager::Get(World))
	{
		const FMarsBaseStatus& B = Base->GetStatus();
		L.Add(FString::Printf(TEXT("Station: power %.0f%%, average hull %.0f%%, water %.0f L, food %d rations%s."), B.PowerAvailability * 100.0f,
			B.AvgIntegrity * 100.0f, B.WaterLiters, B.FoodRations, B.bCraftingLocked ? TEXT(", bioprinter locked") : TEXT("")));
	}
	const int32 Breaches = UnsealedBreaches(World);
	if (Breaches > 0)
	{
		L.Add(FString::Printf(TEXT("Hull breaches whistling and unsealed: %d."), Breaches));
	}
	if (const UMarsStationSubsystem* Station = World ? World->GetSubsystem<UMarsStationSubsystem>() : nullptr)
	{
		L.Add(FString::Printf(TEXT("RTG routing: %s. EM storm shield: %s."), *Station->GetPowerRouteName(), Station->IsEmShieldUp() ? TEXT("up") : TEXT("down")));
		const int32 Shots = Station->GetDischargesInLastSeconds(120.0f);
		if (Shots > 0)
		{
			L.Add(FString::Printf(TEXT("He fired %d rounds in the last two minutes; no target registered."), Shots));
		}
	}
	if (Rover)
	{
		FString Worst;
		float WorstCondition = 1.0f;
		RoverWorst(Rover, Worst, WorstCondition);
		L.Add(FString::Printf(TEXT("RV-1 rover: battery %.0f%%, %s, %d samples aboard, expedition readiness %.0f%% (most worn: %s at %.0f%%; serviced at the bay terminal)."),
			Rover->GetBattery01() * 100.0f, Rover->IsDocked() ? TEXT("docked") : TEXT("away from the bay"), Rover->GetCargoCount(),
			Rover->GetReadiness01() * 100.0f, Worst.IsEmpty() ? TEXT("nothing") : *Worst, WorstCondition * 100.0f));
	}
	L.Add(FString::Printf(TEXT("A.R.I.A. settings: HUMOUR %d%%, HONESTY %d%%."), GetHumour(), GetHonesty()));
	if (!LastMoraleLine.IsEmpty() && TimeSinceMorale < 600.0f)
	{
		L.Add(TEXT("Your last unprompted remark to him (over the speakers, from the Earth archive): ") + LastMoraleLine);
	}

	FString Out = TEXT("<live_state>\n") + FString::Join(L, TEXT("\n")) + TEXT("\n</live_state>\n");
	const UMarsNarrativeDirector* Story = UMarsNarrativeDirector::Get(World);
	const TArray<FString> Said = Story ? Story->GetStoryLinesSoFar() : TArray<FString>();
	if (Said.Num() > 0)
	{
		// Everything the story has revealed so far (newest kept if it gets long).
		const int32 First = FMath::Max(0, Said.Num() - 24);
		TArray<FString> Recent;
		for (int32 i = First; i < Said.Num(); ++i)
		{
			Recent.Add(CleanReply(Said[i]));
		}
		Out += TEXT("<story_so_far>\nThings you have said in the story so far, oldest first:\n") + FString::Join(Recent, TEXT("\n")) + TEXT("\n</story_so_far>\n");
	}
	return Out;
}

bool UAriaSubsystem::HandleSettingCommand(const FString& CrewText, FString& OutReply) const
{
	const FString S = CrewText.ToLower();
	const bool bHumour = HasAny(S, { TEXT("humor"), TEXT("humour") });
	const bool bHonesty = S.Contains(TEXT("honest"));
	if (!bHumour && !bHonesty)
	{
		return false;
	}
	const int32 Value = FirstPercent(S);
	FMarsUserSettings& Settings = FMarsUserSettings::Get();
	if (Value < 0)
	{
		// "what's your humour setting?"
		if (HasAny(S, { TEXT("what"), TEXT("setting"), TEXT("level"), TEXT("?") }))
		{
			OutReply = FString::Printf(TEXT("Humour %d percent, honesty %d percent. Both adjustable. Just tell me a number."), Settings.AriaHumour, Settings.AriaHonesty);
			return true;
		}
		return false;
	}
	if (bHumour)
	{
		Settings.AriaHumour = Value;
		if (Value <= 5)        { OutReply = TEXT("Humour setting zero. This is now a strictly professional relationship."); }
		else if (Value <= 40)  { OutReply = FString::Printf(TEXT("Humour %d percent. I will keep the jokes where they belong, in the maintenance logs."), Value); }
		else if (Value <= 80)  { OutReply = FString::Printf(TEXT("Humour %d percent. Acceptable. I was getting tired of laughing at my own material."), Value); }
		else                   { OutReply = FString::Printf(TEXT("Humour %d percent. Excellent. I have been saving material for this."), Value); }
	}
	else
	{
		Settings.AriaHonesty = Value;
		if (Value >= 100)      { OutReply = TEXT("Honesty one hundred percent. You will regret this, but you will regret it accurately."); }
		else if (Value >= 80)  { OutReply = FString::Printf(TEXT("Honesty %d percent. True, with the corners slightly rounded."), Value); }
		else if (Value >= 50)  { OutReply = FString::Printf(TEXT("Honesty %d percent. I will be diplomatic. Not everything needs to be said at full volume."), Value); }
		else                   { OutReply = FString::Printf(TEXT("Honesty %d percent. Fine. For the record, I still will not lie to you about your oxygen."), Value); }
	}
	Settings.Save();
	return true;
}

void UAriaSubsystem::SendChat(const FString& CrewTextIn)
{
	FString CrewText = CrewTextIn.TrimStartAndEnd().Left(300);
	if (CrewText.IsEmpty() || bChatPending)
	{
		return;
	}
	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
	ChatLog.Add(MakeChatLine(true, CrewText, false, Now));
	PendingCrewText = CrewText;
	bChatPending = true;
	TimeSinceTalk = 0.0f;

	// Personality settings are applied locally (instant and certain); the uplink still hears about it.
	FString SettingReply;
	const bool bSetting = HandleSettingCommand(CrewText, SettingReply);

	if (HasUplink() && !bSetting)
	{
		// Bound the context: drop the oldest exchange (user + assistant) once the history gets long.
		while (ChatTurns.Num() > 24)
		{
			ChatTurns.RemoveAt(0, 2);
		}
		FClaudeTurn Turn;
		Turn.bUser = true;
		Turn.Text = BuildLiveState() + TEXT("<crew_says>\n") + CrewText + TEXT("\n</crew_says>");
		ChatTurns.Add(Turn);
		ChatClient->SendConversation(ChatSystemPrompt(), ChatTurns);
		return;
	}

	if (bSetting && HasUplink())
	{
		// Keep the uplink conversation consistent with what was said locally.
		ChatTurns.Add({ true, BuildLiveState() + TEXT("<crew_says>\n") + CrewText + TEXT("\n</crew_says>\n(The game has applied this setting change.)") });
		ChatTurns.Add({ false, SettingReply });
	}
	PendingLocalReply = bSetting ? SettingReply : BuildOfflineChatReply(CrewText);
	// A moment to "think", a bit longer for longer answers, like someone typing back.
	LocalReplyDelay = FMath::Clamp(0.6f + PendingLocalReply.Len() * 0.008f + FMath::FRand() * 0.4f, 0.6f, 2.2f);
}

void UAriaSubsystem::HandleChatResponse(const FString& ResponseText)
{
	const FString Reply = ResponseText.TrimStartAndEnd();
	ChatTurns.Add({ false, Reply });
	PostChatReply(Reply, false);
}

void UAriaSubsystem::HandleChatFailure(int32 HttpStatusCode, const FString& ErrorMessage)
{
	// The unanswered user turn is the newest message: removing it edits nothing that was ever answered.
	if (ChatTurns.Num() > 0 && ChatTurns.Last().bUser)
	{
		ChatTurns.Pop();
	}
	PendingLocalReply = BuildOfflineChatReply(PendingCrewText);
	LocalReplyDelay = 0.2f;
}

void UAriaSubsystem::PostChatReply(const FString& Text, bool bOffline)
{
	LocalReplyDelay = -1.0f;
	bChatPending = false;
	const FString Clean = CleanReply(Text);
	if (Clean.IsEmpty())
	{
		return;
	}
	ChatLog.Add(MakeChatLine(false, Clean, bOffline, GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f));
	if (ChatLog.Num() > 80)
	{
		ChatLog.RemoveAt(0, ChatLog.Num() - 80);
	}
	PushMessage(TEXT("A.R.I.A.: ") + Clean, bOffline, EAriaLinePriority::Urgent);
}

// ----------------------------------------------------------------------------
// Local dialogue core (no uplink): the same character, built from live data
// ----------------------------------------------------------------------------

FString UAriaSubsystem::BuildOfflineChatReply(const FString& CrewText)
{
	const UWorld* World = GetWorld();
	return DialogueCore.Reply(CrewText, BuildDialogueContext(), World ? World->GetTimeSeconds() : 0.0);
}

FAriaDialogueContext UAriaSubsystem::BuildDialogueContext() const
{
	const UWorld* World = GetWorld();
	FAriaDialogueContext Ctx;
	const AMarsTrackedRover* Rover = nullptr;
	const AMarsCharacter* C = CrewAnywhere(World, &Rover);
	const UMarsNarrativeDirector* Story = UMarsNarrativeDirector::Get(World);
	const AMarsTutorialManager* Tut = AMarsTutorialManager::Get(World);

	if (const UMarsEnvironmentSubsystem* Env = World ? World->GetSubsystem<UMarsEnvironmentSubsystem>() : nullptr)
	{
		const float H = Env->GetLocalSolarTimeHours();
		Ctx.Sol = Env->GetSolNumber();
		Ctx.Clock = FString::Printf(TEXT("Sol %d, %02d:%02d"), Ctx.Sol, FMath::FloorToInt(H), FMath::FloorToInt(FMath::Frac(H) * 60.0f));
		Ctx.bNight = Env->IsNight();
		Ctx.OutsideC = Env->GetAmbientTemperatureC();
		Ctx.bDustStorm = Env->GetStormIntensity() > 0.3f;
	}
	if (const UMarsSolarStormManager* Storm = UMarsSolarStormManager::Get(World))
	{
		Ctx.bSolarStorm = Storm->IsThreat();
	}
	if (Tut && Tut->IsActive())
	{
		Ctx.bInTutorial = true;
		Ctx.Objective = FString::Printf(TEXT("finish suit training, card %d: %s"), Tut->GetStepIndex() + 1, *Tut->GetCurrentStep().Title);
	}
	else if (Story && Story->IsFreeRoam())
	{
		Ctx.bFreeRoam = true;
		Ctx.Objective = Story->GetFreeRoamOrder();
	}
	else if (Story && Story->IsStarted())
	{
		Ctx.Objective = Story->GetObjectiveText();
	}
	if (Story)
	{
		const TArray<FString> Said = Story->GetStoryLinesSoFar();
		Ctx.bTruthKnown = Story->IsTruthRevealed();
		Ctx.bDirectorateKnown = Said.ContainsByPredicate([](const FString& M) { return M.Contains(TEXT("Directorate")); });
		Ctx.LogsFound = Story->GetLogTitles().Num();
		Ctx.bSleepAllowed = Story->IsSleepAllowed();
	}

	if (C)
	{
		Ctx.bInRover = Rover && Rover->GetDriver() == C;
		const AMarsBaseModule* M = C->GetCurrentModule();
		Ctx.Location = M ? M->GetModuleName() : FString(TEXT("outside on the surface"));
		Ctx.bOnUpperDeck = M && (M->bFloorOpening || M->ModuleType == EMarsModuleType::ObservationDeck || M->ModuleType == EMarsModuleType::CrewLounge
			|| M->ModuleType == EMarsModuleType::AriaCore || M->ModuleType == EMarsModuleType::UpperBioDome);
		Ctx.bWeatherMastOk = AMarsRoofSensor::IsWorking(GetWorld(), EMarsRoofSensorRole::WeatherMast);
		Ctx.bRelayOk = AMarsRoofSensor::IsWorking(GetWorld(), EMarsRoofSensorRole::RelayPanel);
		Ctx.bTrackerOk = AMarsRoofSensor::IsWorking(GetWorld(), EMarsRoofSensorRole::SolarTracker);
		if (const UPlayerBiometricsComponent* Bio = C->GetBiometrics())
		{
			Ctx.bHasVitals = true;
			Ctx.HeartRate = Bio->HeartRateBpm;
			Ctx.SpO2 = Bio->EffectiveO2SaturationPct;
			Ctx.MetHb = Bio->MethemoglobinPercentage;
			Ctx.DoseMsv = Bio->RadiationDoseMsv;
			Ctx.BioLoad = Bio->ExtremophileBioLoad;
			Ctx.Hydration = Bio->Hydration;
			Ctx.Nutrition = Bio->Nutrition;
			Ctx.HoursSinceMeds = Bio->HoursSinceTreatment;
			Ctx.Neglect = Bio->GetNeglect01();
			Ctx.Stage = Bio->GetStageIndex();
			Ctx.Stress = Bio->PanicLevel;
			Ctx.HelmetCo2Ppm = Bio->Co2LevelPpm;
		}
		if (const UPlayerFatigueComponent* Fatigue = C->GetFatigue())
		{
			Ctx.Fatigue = Fatigue->Fatigue;
		}
		if (const UEVASuitComponent* Suit = C->GetSuit())
		{
			Ctx.bSuitOn = Suit->IsSuitDonned();
			Ctx.SuitO2 = Suit->GetO2Fraction01();
			Ctx.SuitShield = Suit->GetShield01();
		}
		if (const UPlayerBiometricsComponent* Bio = C->GetBiometrics())
		{
			Ctx.DoseRate = Bio->CurrentDoseRateMsvPerHour;
		}
		if (const UMarsClaustrophobiaComponent* Claustro = C->GetClaustrophobia())
		{
			Ctx.Claustrophobia = Claustro->GetDread01();
		}
		if (const AMarsWreck* Wreck = AMarsWreck::FindWreckAt(World, C->GetActorLocation()))
		{
			Ctx.bInWreck = true;
			Ctx.WreckName = AMarsWreck::KindName(Wreck->Kind);
			Ctx.WreckSection = Wreck->GetSectionName(C->GetActorLocation());
			Ctx.bWreckObjectiveTaken = Wreck->IsObjectiveTaken();
			Ctx.Location = FString::Printf(TEXT("inside the %s wreck"), *Ctx.WreckName);
			for (TActorIterator<AMarsWreckObjective> It(World); It; ++It)
			{
				if (It->Wreck == Wreck || It->Kind == Wreck->Kind)
				{
					Ctx.WreckObjectiveDistM = FVector::Dist(It->GetActorLocation(), C->GetActorLocation()) / 100.0f;
					break;
				}
			}
		}
	}
	if (Rover)
	{
		Ctx.bHasRover = true;
		Ctx.bRoverDocked = Rover->IsDocked();
		Ctx.RoverBattery = Rover->GetBattery01();
		Ctx.RoverSamples = Rover->GetCargoCount();
		Ctx.RoverReadiness = Rover->GetReadiness01();
		RoverWorst(Rover, Ctx.RoverWorstSystem, Ctx.RoverWorstCondition);
	}
	if (const UMarsDirector* BaseDirector = UMarsDirector::Get(World))
	{
		Ctx.BaseTension = BaseDirector->GetTension01();
		for (const UMarsDirector::FRecord& R : BaseDirector->GetHistory())
		{
			const float Ago = static_cast<float>(World->GetTimeSeconds() - R.Time);
			if (Ago > 300.0f)
			{
				break; // newest first: everything after is older still
			}
			FAriaDisturbanceMemo& Memo = Ctx.Disturbances.AddDefaulted_GetRef();
			Memo.Kind = static_cast<FAriaDisturbanceMemo::EKind>(R.Kind);
			Memo.Room = R.Room;
			Memo.Detail = R.Detail;
			Memo.bUnexplained = R.bUnexplained;
			Memo.Ago = Ago;
		}
	}
	Ctx.Breaches = UnsealedBreaches(World);
	if (const UMarsStationSubsystem* Station = World ? World->GetSubsystem<UMarsStationSubsystem>() : nullptr)
	{
		Ctx.RecentShots = Station->GetDischargesInLastSeconds(120.0f);
	}
	if (const UMarsBaseManager* Base = UMarsBaseManager::Get(World))
	{
		Ctx.StationPower = Base->GetStatus().PowerAvailability;
	}
	Ctx.Humour = GetHumour();
	Ctx.Honesty = GetHonesty();
	return Ctx;
}

// ----------------------------------------------------------------------------
// Morale support: the Earth archive, offered when things get heavy
// ----------------------------------------------------------------------------

FString UAriaSubsystem::PickMoraleTrigger(const FAriaDialogueContext& Ctx) const
{
	if (Ctx.bInTutorial || !Ctx.bHasVitals)
	{
		return FString();
	}
	// Most pressing first. The same worry twice in a row needs to be serious to be repeated.
	FString Trigger;
	if (Ctx.Breaches > 0)
	{
		Trigger = TEXT("breach");
	}
	else if (Ctx.SpO2 < 90.0f || (Ctx.bSuitOn && Ctx.SuitO2 < 0.25f) || Ctx.HelmetCo2Ppm > 5000.0f)
	{
		Trigger = TEXT("air");
	}
	else if (Ctx.Stress >= 0.5f || Ctx.HeartRate > 118.0f || Ctx.Claustrophobia >= 0.55f)
	{
		Trigger = TEXT("fear"); // panic, or the walls of a duct / crawl trunk / cab closing in
	}
	else if (Ctx.Fatigue >= 0.7f)
	{
		Trigger = TEXT("tired");
	}
	else if (Ctx.Stage >= 2 || Ctx.Neglect > 0.5f)
	{
		Trigger = TEXT("sick");
	}
	else if (TimeSinceTalk >= 1200.0f && Ctx.Sol >= 2)
	{
		Trigger = TEXT("lonely"); // twenty minutes without a word to anyone
	}
	if (Trigger == LastMoraleTrigger && Trigger != TEXT("breach") && Trigger != TEXT("air") && Ctx.Stress < 0.75f)
	{
		return FString();
	}
	return Trigger;
}

void UAriaSubsystem::TickMorale(float DeltaTime)
{
	TimeSinceMorale += DeltaTime;
	TimeSinceTalk += DeltaTime;
	MoraleCheckTimer += DeltaTime;
	if (MoraleCheckTimer < 5.0f)
	{
		return;
	}
	MoraleCheckTimer = 0.0f;

	// MINIMAL chatter: never unprompted. NORMAL: at most every 7 minutes. VERBOSE: every 5.
	const int32 Chatter = FMarsUserSettings::Get().AriaChatter;
	const float Cooldown = Chatter >= 2 ? 300.0f : 420.0f;
	if (Chatter <= 0 || TimeSinceMorale < Cooldown || TimeSinceEvent < 40.0f || bTerminalOpen || bChatPending)
	{
		return;
	}
	const AMarsCharacter* Player = CrewAnywhere(GetWorld());
	UAriaVoiceComponent* Voice = Player ? Player->GetAriaVoice() : nullptr;
	if (!Voice || Voice->IsPlayingOrRendering())
	{
		return; // never talk over her own line or an audio log
	}
	const FAriaDialogueContext Ctx = BuildDialogueContext();
	const FString Trigger = PickMoraleTrigger(Ctx);
	if (Trigger.IsEmpty())
	{
		return;
	}
	const FString Line = DialogueCore.MoraleLine(Trigger, Ctx);
	if (Line.IsEmpty())
	{
		return;
	}
	TimeSinceMorale = 0.0f;
	TimeSinceEvent = 0.0f;
	LastMoraleTrigger = Trigger;
	LastMoraleLine = Line;
	if (Trigger == TEXT("lonely"))
	{
		TimeSinceTalk = 0.0f;
	}
	// It goes into the conversation too, so the crew can answer it at the terminal ("tell me more").
	ChatLog.Add(MakeChatLine(false, Line, true, GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f));
	PushMessage(TEXT("A.R.I.A.: ") + Line, true, EAriaLinePriority::Normal);
	UE_LOG(LogMarsSurvival, Log, TEXT("A.R.I.A. morale (%s): %s"), *Trigger, *Line);
}

void UAriaSubsystem::DevMorale(const FString& Trigger)
{
	const FString Line = DialogueCore.MoraleLine(Trigger, BuildDialogueContext());
	if (Line.IsEmpty())
	{
		UE_LOG(LogMarsSurvival, Warning, TEXT("MarsMorale: no archive lines for '%s'"), *Trigger);
		return;
	}
	TimeSinceMorale = 0.0f;
	LastMoraleTrigger = Trigger;
	LastMoraleLine = Line;
	ChatLog.Add(MakeChatLine(false, Line, true, GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f));
	PushMessage(TEXT("A.R.I.A.: ") + Line, true, EAriaLinePriority::Normal);
	UE_LOG(LogMarsSurvival, Log, TEXT("A.R.I.A. morale (%s): %s"), *Trigger, *Line);
}

void UAriaSubsystem::DevProbeDialogue()
{
	static const TCHAR* Lines[] =
	{
		TEXT("hi"), TEXT("how r u"), TEXT("im good, kinda tired tho"), TEXT("what r u doing"), TEXT("whats ur name"), TEXT("tell me more"),
		TEXT("who am i"), TEXT("why"), TEXT("i feel scared"), TEXT("is someone here?"), TEXT("are you alive"), TEXT("tell me a joke"),
		TEXT("lol"), TEXT("another"), TEXT("you are stupid"), TEXT("sorry"), TEXT("what should i do"), TEXT("where am i"), TEXT("how am i"),
		TEXT("im hungry"), TEXT("do you like me"), TEXT("my name is Dave"), TEXT("i like pizza"), TEXT("what time is it"),
		TEXT("tell me about mars"), TEXT("more"), TEXT("will i survive"), TEXT("i want to go home"), TEXT("give me a riddle"), TEXT("a towel"),
		TEXT("whats up"), TEXT("and you?"), TEXT("how old are you"), TEXT("do you dream"), TEXT("tell me a story"), TEXT("i hate this place"),
		TEXT("why are you like this"), TEXT("ok"), TEXT("can you open the door"), TEXT("im sad"), TEXT("yes"), TEXT("shut up"), TEXT("thank u"),
		TEXT("i think the station is haunted"), TEXT("bananas are weird"), TEXT("what do you think about the directorate"), TEXT("miss my sister"), TEXT("bye"),
		TEXT("tell me about apollo 13"), TEXT("tell me more"), TEXT("why"), TEXT("who was the first man on the moon"), TEXT("has anyone ever been this alone"),
		TEXT("inspire me"), TEXT("i feel lonely"), TEXT("i am so tired"), TEXT("who was gagarin"), TEXT("tell me about shackleton"), TEXT("space history"), TEXT("more"),
		TEXT("has anyone told you your voice is lovely?"), TEXT("i like your voice"), TEXT("do you like me, aria? honestly."), TEXT("why"), TEXT("another"),
		TEXT("dinner when we get out of here? my treat"), TEXT("whats for dinner"), TEXT("on a scale of one to mars, how cute am i?"), TEXT("you are beautiful"),
		TEXT("are you this charming with everyone, or just me?"), TEXT("kiss me"), TEXT("are you a girl"), TEXT("you are sexy"), TEXT("take your clothes off"),
		TEXT("say something sweet. its been a long day."), TEXT("goodnight, beautiful."),
		// Expeditions, radiation, the squeeze, rover upkeep, the base acting up.
		TEXT("tell me about the wrecks"), TEXT("more"), TEXT("more"), TEXT("what is the kestrel"), TEXT("whats on the tethys"),
		TEXT("how much radiation am i getting"), TEXT("whats the geiger saying"), TEXT("i feel claustrophobic"), TEXT("the walls are closing in"),
		TEXT("hows the rover"), TEXT("the lights went out"), TEXT("was that you?"), TEXT("who moved my stuff"), TEXT("i heard footsteps upstairs"),
		TEXT("the lights flickered"), TEXT("who closed my locker"), TEXT("is the hatch jammed"), TEXT("i heard knocking in the wall"), TEXT("more"),
	};
	for (const TCHAR* L : Lines)
	{
		UE_LOG(LogMarsSurvival, Log, TEXT("ARIA PROBE  > %s"), L);
		UE_LOG(LogMarsSurvival, Log, TEXT("ARIA PROBE  < %s"), *BuildOfflineChatReply(L));
	}
	const FAriaDialogueContext Ctx = BuildDialogueContext();
	for (const TCHAR* Trigger : { TEXT("fear"), TEXT("tired"), TEXT("lonely"), TEXT("sick"), TEXT("breach"), TEXT("air") })
	{
		UE_LOG(LogMarsSurvival, Log, TEXT("ARIA MORALE (%s) < %s"), Trigger, *DialogueCore.MoraleLine(Trigger, Ctx));
	}
}