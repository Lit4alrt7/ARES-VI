#include "Core/MarsGameMode.h"

#include "MarsSurvival.h"
#include "AI/AriaSubsystem.h"
#include "Core/MarsHUD.h"
#include "Core/MarsSaveGame.h"
#include "UI/MarsInventoryWidget.h"
#include "UI/MarsArcadeWidget.h"
#include "UI/MarsAriaTerminalWidget.h"
#include "UI/MarsCctvWidget.h"
#include "UI/MarsEpilogueWidget.h"
#include "UI/MarsMinigameWidget.h"
#include "Stations/MarsCctvBank.h"
#include "Base/MarsBaseModule.h"
#include "Core/MarsNarrativeDirector.h"
#include "World/MarsWaypointTrail.h"
#include "Player/PlayerBiometricsComponent.h"
#include "Core/MarsUserSettings.h"
#include "Player/MarsCharacter.h"
#include "Player/MarsClaustrophobiaComponent.h"
#include "Core/MarsDirector.h"
#include "UI/IntroBriefingWidget.h"
#include "UI/SplashIntroWidget.h"
#include "Core/MarsTutorialManager.h"
#include "Audio/MarsAudioManager.h"
#include "World/MarsShuttle.h"
#include "World/MarsSolarStormManager.h"
#include "Hallucination/HallucinationPhantom.h"
#include "EngineUtils.h"
#include "World/MarsStationSubsystem.h"
#include "Blueprint/UserWidget.h"
#include "Containers/Ticker.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "Misc/Paths.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "UnrealClient.h"

AMarsGameMode::AMarsGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	DefaultPawnClass = AMarsCharacter::StaticClass();
	HUDClass = AMarsHUD::StaticClass();
}

void AMarsGameMode::BeginPlay()
{
	Super::BeginPlay();
	RemainingSeconds = CommWindowMinutes * 60.0f;

	if (UMarsStationSubsystem* Station = GetWorld()->GetSubsystem<UMarsStationSubsystem>())
	{
		Station->OnEarthContactEstablished.AddDynamic(this, &AMarsGameMode::HandleEarthContact);
	}

	// Dev capture: "-AutoShot=8,30" grabs in-engine screenshots (UI included) at those real-time seconds.
	FString ShotList;
	if (FParse::Value(FCommandLine::Get(), TEXT("AutoShot="), ShotList, false))
	{
		TArray<FString> Parts;
		ShotList.ParseIntoArray(Parts, TEXT(","));
		TSharedRef<TArray<float>> Times = MakeShared<TArray<float>>();
		for (const FString& P : Parts)
		{
			Times->Add(FCString::Atof(*P));
		}
		TSharedRef<float> Elapsed = MakeShared<float>(0.0f);
		TSharedRef<int32> NextIndex = MakeShared<int32>(0);
		const bool bSpin = FParse::Param(FCommandLine::Get(), TEXT("AutoSpin"));
		TWeakObjectPtr<UWorld> WeakWorld = GetWorld();
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Times, Elapsed, NextIndex, bSpin, WeakWorld](float Dt)
		{
			*Elapsed += Dt;
			if (Times->IsValidIndex(*NextIndex) && *Elapsed >= (*Times)[*NextIndex])
			{
				// Saved/Screenshots/<Platform>/ScreenShotNNNNN.png (UI included).
				if (WeakWorld.IsValid())
				{
					if (APlayerController* ShotPC = WeakWorld->GetFirstPlayerController())
					{
						ShotPC->ConsoleCommand(TEXT("shot showui"), false);
					}
					UE_LOG(LogMarsSurvival, Log, TEXT("AutoShot %d at %.1f s"), *NextIndex, *Elapsed);
				}
				++(*NextIndex);
				// "-AutoSpin": turn 90 degrees after each capture to survey the room.
				if (bSpin && WeakWorld.IsValid())
				{
					if (APlayerController* PC = WeakWorld->GetFirstPlayerController())
					{
						PC->SetControlRotation(FRotator(0.0f, PC->GetControlRotation().Yaw + 90.0f, 0.0f));
					}
				}
			}
			return Times->IsValidIndex(*NextIndex);
		}));
	}

	// Dev capture: "-AutoClip=6,8" saves every rendered frame (UI included) from 6 s to 14 s as
	// Saved/Screenshots/Clip/frame_NNNNN.png. Run it with "-BENCHMARK -FPS=24 -UseFixedTimeStep": each frame is then
	// exactly 1/24 s of game time, so the sequence plays back smoothly however long each frame takes to render and save.
	FString ClipSpec;
	if (FParse::Value(FCommandLine::Get(), TEXT("AutoClip="), ClipSpec, false))
	{
		FString StartText = ClipSpec;
		FString LengthText = TEXT("6");
		ClipSpec.Split(TEXT(","), &StartText, &LengthText);
		const float ClipStart = FMath::Max(FCString::Atof(*StartText), 0.0f);
		const float ClipEnd = ClipStart + FMath::Clamp(FCString::Atof(*LengthText), 0.1f, 120.0f);
		const FString ClipDir = FPaths::ScreenShotDir() / TEXT("Clip");
		TSharedRef<float> ClipElapsed = MakeShared<float>(0.0f);
		TSharedRef<int32> ClipFrame = MakeShared<int32>(0);
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([ClipElapsed, ClipFrame, ClipStart, ClipEnd, ClipDir](float Dt)
		{
			*ClipElapsed += Dt;
			if (*ClipElapsed < ClipStart)
			{
				return true;
			}
			if (*ClipElapsed > ClipEnd)
			{
				UE_LOG(LogMarsSurvival, Log, TEXT("AutoClip done: %d frames from %.1f s to %.1f s"), *ClipFrame, ClipStart, ClipEnd);
				return false;
			}
			FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("%s/frame_%05d.png"), *ClipDir, *ClipFrame), true, false);
			++(*ClipFrame);
			return true;
		}));
	}

	// Dev perf: "-LogFps" logs frames per second, the slowest frame and where the player is, once a second.
	if (FParse::Param(FCommandLine::Get(), TEXT("LogFps")))
	{
		struct FFpsWindow { float Time = 0.0f; float Worst = 0.0f; int32 Frames = 0; };
		TSharedRef<FFpsWindow> Window = MakeShared<FFpsWindow>();
		TWeakObjectPtr<UWorld> WeakWorld = GetWorld();
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Window, WeakWorld](float Dt)
		{
			if (!WeakWorld.IsValid())
			{
				return false;
			}
			Window->Time += Dt;
			Window->Worst = FMath::Max(Window->Worst, Dt);
			++Window->Frames;
			if (Window->Time >= 1.0f)
			{
				const AMarsCharacter* Player = Cast<AMarsCharacter>(UGameplayStatics::GetPlayerPawn(WeakWorld.Get(), 0));
				const AMarsBaseModule* Where = Player ? Player->GetCurrentModule() : nullptr;
				const UMarsClaustrophobiaComponent* Claustro = Player ? Player->GetClaustrophobia() : nullptr;
				const UMarsDirector* Base = UMarsDirector::Get(WeakWorld.Get());
				UE_LOG(LogMarsSurvival, Log, TEXT("Fps %.0f (worst frame %.0f ms) in %s  cramped %.2f dread %.2f tension %.2f"), Window->Frames / Window->Time, Window->Worst * 1000.0f,
					Where ? *Where->GetModuleName() : TEXT("outside"), Claustro ? Claustro->GetCramped01() : 0.0f, Claustro ? Claustro->GetDread01() : 0.0f,
					Base ? Base->GetTension01() : 0.0f);
				*Window = FFpsWindow();
			}
			return true;
		}));
	}

	// Dev capture: "-DevCmdAt=6 -DevCmd=MarsSetStage 3|MarsSpawnPhantom" runs console commands at N seconds.
	// Further batches: "-DevCmd2At=8 -DevCmd2=..." up to "-DevCmd9At=..." (e.g. teleport first, then use; or a survey).
	for (const TCHAR* Suffix : { TEXT(""), TEXT("2"), TEXT("3"), TEXT("4"), TEXT("5"), TEXT("6"), TEXT("7"), TEXT("8"), TEXT("9") })
	{
		float DevAt = -1.0f;
		FString DevCmds;
		if (FParse::Value(FCommandLine::Get(), *FString::Printf(TEXT("DevCmd%sAt="), Suffix), DevAt) &&
			FParse::Value(FCommandLine::Get(), *FString::Printf(TEXT("DevCmd%s="), Suffix), DevCmds, false))
		{
			FTimerHandle DevHandle;
			GetWorldTimerManager().SetTimer(DevHandle, FTimerDelegate::CreateWeakLambda(this, [this, DevCmds]()
			{
				TArray<FString> Cmds;
				DevCmds.ParseIntoArray(Cmds, TEXT("|"));
				if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
				{
					for (const FString& Cmd : Cmds)
					{
						PC->ConsoleCommand(Cmd.Replace(TEXT("_"), TEXT(" ")), true);
					}
				}
			}), DevAt, false);
		}
	}

	// Dev capture: "-AutoInventoryAt=8" opens the inventory screen after N seconds.
	float AutoInvAt = -1.0f;
	if (FParse::Value(FCommandLine::Get(), TEXT("AutoInventoryAt="), AutoInvAt) && AutoInvAt > 0.0f)
	{
		FTimerHandle InvHandle;
		GetWorldTimerManager().SetTimer(InvHandle, FTimerDelegate::CreateWeakLambda(this, [this]() { ToggleInventory(); }), AutoInvAt, false);
	}

	// Dev capture: "-AutoRecAt=6" opens the rec console after N seconds ("-AutoRecPlay" also starts a run).
	float AutoRecAt = -1.0f;
	if (FParse::Value(FCommandLine::Get(), TEXT("AutoRecAt="), AutoRecAt) && AutoRecAt > 0.0f)
	{
		FTimerHandle RecHandle;
		GetWorldTimerManager().SetTimer(RecHandle, FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			OpenRecConsole();
			if (RecConsole && FParse::Param(FCommandLine::Get(), TEXT("AutoRecPlay")))
			{
				RecConsole->DevStartRun();
			}
		}), AutoRecAt, false);
	}

	// Dev capture: "-AutoPauseAt=12" opens the pause menu after N real seconds.
	float AutoPauseAt = -1.0f;
	if (FParse::Value(FCommandLine::Get(), TEXT("AutoPauseAt="), AutoPauseAt) && AutoPauseAt > 0.0f)
	{
		FTimerHandle PauseHandle;
		GetWorldTimerManager().SetTimer(PauseHandle, FTimerDelegate::CreateWeakLambda(this, [this]() { ShowPauseMenu(bMissionOver); }), AutoPauseAt, false);
	}

	// Dev capture: "-StartAt=MED" teleports the player into the first module whose name contains the text.
	FString StartAt;
	if (FParse::Value(FCommandLine::Get(), TEXT("StartAt="), StartAt))
	{
		FTimerHandle StartHandle;
		GetWorldTimerManager().SetTimer(StartHandle, FTimerDelegate::CreateWeakLambda(this, [this, StartAt]()
		{
			APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
			for (TActorIterator<AMarsBaseModule> It(GetWorld()); It && Pawn; ++It)
			{
				if (It->GetModuleName().Contains(StartAt))
				{
					Pawn->SetActorLocation(It->GetActorTransform().TransformPosition(FVector(-It->RoomSize.X * 0.35f, 0.0f, 100.0f)), false, nullptr, ETeleportType::TeleportPhysics);
					if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
					{
						PC->SetControlRotation(FRotator(-5.0f, It->GetActorRotation().Yaw, 0.0f));
					}
					break;
				}
			}
		}), 1.5f, false);
	}

	// Level reloads from the pause menu: "?MarsLoad=<slot>" restores a save, "?MarsRestart" skips the intro.
	const FString LoadSlot = UGameplayStatics::ParseOption(OptionsString, TEXT("MarsLoad"));
	if (!LoadSlot.IsEmpty())
	{
		FTimerDelegate Load = FTimerDelegate::CreateWeakLambda(this, [this, LoadSlot]() { ApplySaveSlot(LoadSlot); });
		GetWorldTimerManager().SetTimerForNextTick(Load);
		return;
	}
	if (UGameplayStatics::HasOption(OptionsString, TEXT("MarsRestart")))
	{
		GetWorldTimerManager().SetTimerForNextTick(this, &AMarsGameMode::StartOpeningSequence);
		return;
	}

	// "-NoBriefing" on the command line skips the intro (handy while iterating).
	if (bShowIntroBriefing && !FParse::Param(FCommandLine::Get(), TEXT("NoBriefing")))
	{
		// Next tick: the player controller, pawn and HUD exist by then.
		GetWorldTimerManager().SetTimerForNextTick(this, &AMarsGameMode::ShowSplash);
	}
	else
	{
		GetWorldTimerManager().SetTimerForNextTick(this, &AMarsGameMode::StartOpeningSequence);
	}
}

void AMarsGameMode::ShowBriefing()
{
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	if (!PC)
	{
		return;
	}
	Briefing = CreateWidget<UIntroBriefingWidget>(PC, UIntroBriefingWidget::StaticClass());
	if (!Briefing)
	{
		return;
	}
	Briefing->OnFinished.AddUObject(this, &AMarsGameMode::FinishBriefing);
	Briefing->AddToViewport(100);

	if (AMarsHUD* Hud = Cast<AMarsHUD>(PC->GetHUD()))
	{
		Hud->SetHUDVisible(false);
	}

	FInputModeUIOnly Mode;
	Mode.SetWidgetToFocus(Briefing->TakeWidget());
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::LockAlways);
	PC->SetInputMode(Mode);
	PC->bShowMouseCursor = false;
	UGameplayStatics::SetGamePaused(this, true);
}

void AMarsGameMode::FinishBriefing()
{
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	if (Briefing)
	{
		Briefing->RemoveFromParent();
		Briefing = nullptr;
	}
	UGameplayStatics::SetGamePaused(this, false);
	if (PC)
	{
		PC->SetInputMode(FInputModeGameOnly());
		PC->bShowMouseCursor = false;
		if (AMarsHUD* Hud = Cast<AMarsHUD>(PC->GetHUD()))
		{
			Hud->SetHUDVisible(true);
		}
	}
	if (AMarsCharacter* Player = Cast<AMarsCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
	{
		Player->ShowNotification(FText::FromString(TEXT("SUIT TELEMETRY INITIALISED")), 3.0f);
		if (UMarsAudioManager* Audio = Player->GetAudioManager())
		{
			Audio->StopMusic(6.0f);
		}
	}
	StartOpeningSequence();
}

void AMarsGameMode::ShowSplash()
{
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	if (!PC)
	{
		return;
	}
	Splash = CreateWidget<USplashIntroWidget>(PC, USplashIntroWidget::StaticClass());
	if (!Splash)
	{
		ShowBriefing();
		return;
	}
	Splash->OnStartMission.AddLambda([this]()
	{
		if (Splash)
		{
			Splash->RemoveFromParent();
			Splash = nullptr;
		}
		ShowBriefing();
	});
	Splash->OnContinueMission.AddLambda([this]()
	{
		if (Splash)
		{
			Splash->RemoveFromParent();
			Splash = nullptr;
		}
		ApplySaveSlot(UMarsSaveGame::MostRecentSlot());
	});
	Splash->AddToViewport(110);
	if (AMarsHUD* Hud = Cast<AMarsHUD>(PC->GetHUD()))
	{
		Hud->SetHUDVisible(false);
	}
	FInputModeUIOnly Mode;
	Mode.SetWidgetToFocus(Splash->TakeWidget());
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::LockAlways);
	PC->SetInputMode(Mode);
	PC->bShowMouseCursor = true;
	UGameplayStatics::SetGamePaused(this, true);
}

void AMarsGameMode::StartOpeningSequence()
{
	// Stranded: the shuttle outside the airlock viewport lifts off into the storm.
	for (TActorIterator<AMarsShuttle> It(GetWorld()); It; ++It)
	{
		It->OnDeparted.AddUObject(this, &AMarsGameMode::HandleShuttleDeparted);
		It->StartDeparture();
		break;
	}

	FActorSpawnParameters Params;
	Tutorial = GetWorld()->SpawnActor<AMarsTutorialManager>(AMarsTutorialManager::StaticClass(), FTransform::Identity, Params);
	if (Tutorial)
	{
		Tutorial->StartTutorial();
	}
	if (UMarsNarrativeDirector* Story = UMarsNarrativeDirector::Get(this))
	{
		Story->StartStory();
	}
	GetWorld()->SpawnActor<AMarsWaypointTrail>(AMarsWaypointTrail::StaticClass(), FTransform::Identity);
}

void AMarsGameMode::HandleShuttleDeparted()
{
	if (UAriaSubsystem* Aria = GetWorld()->GetSubsystem<UAriaSubsystem>())
	{
		Aria->SayScripted(TEXT("A.R.I.A.: Supply shuttle away. It is just us now. Sol one, morning, weather calm. Airlock pressure nominal - stow your suit, settle in, and learn the station. There is no hurry today."));
	}
	// First checkpoint a few seconds after the shuttle is gone.
	CheckpointTimer = FMath::Max(CheckpointIntervalSeconds - 8.0f, 0.0f);
}

void AMarsGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bMissionOver)
	{
		// Let the end card breathe, then offer load / restart / quit.
		if (EndMenuDelay > 0.0f)
		{
			EndMenuDelay -= DeltaSeconds;
			if (EndMenuDelay <= 0.0f && !PauseMenu && !Epilogue)
			{
				// A won campaign earns its epilogue before the end menu.
				if (bVictory && !bEpilogueShown)
				{
					ShowEpilogue();
				}
				else
				{
					ShowPauseMenu(true);
				}
			}
		}
		return;
	}
	MissionElapsed += DeltaSeconds;
	UpdateInterruptGuard();

	// Automatic checkpoints: only inside a pressurised module, never during Stage 4 collapse.
	CheckpointTimer += DeltaSeconds;
	if (CheckpointTimer >= CheckpointIntervalSeconds)
	{
		const AMarsCharacter* Player = Cast<AMarsCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
		if (Player && !Player->IsDead() && Player->GetCurrentModule() && Player->GetBiometrics() && Player->GetBiometrics()->GetStageIndex() < 4)
		{
			SaveCheckpoint(TEXT("AUTO CHECKPOINT"));
			return;
		}
		CheckpointTimer = CheckpointIntervalSeconds - 15.0f; // could not save here: retry soon if we could not save now
	}

	if (CommWindowMinutes <= 0.0f)
	{
		return;
	}
	RemainingSeconds = FMath::Max(RemainingSeconds - DeltaSeconds, 0.0f);
	if (RemainingSeconds <= 0.0f)
	{
		EndMission(false, TEXT("COMM WINDOW CLOSED - SOLAR CONJUNCTION. NO CONTACT WITH EARTH FOR 14 SOLS."));
	}
}

void AMarsGameMode::HandleEarthContact()
{
	EndMission(true, TEXT("QUANTUM LINK ESTABLISHED. EARTH ACKNOWLEDGES. RESCUE ASSET DISPATCHED."));
}

void AMarsGameMode::NotifyPlayerDied(FName Cause)
{
	EndMission(false, FString::Printf(TEXT("CREW MEMBER DECEASED. CAUSE: %s"), *Cause.ToString().ToUpper()));
}

void AMarsGameMode::EndMission(bool bInVictory, const FString& Reason)
{
	if (bMissionOver)
	{
		return;
	}
	bMissionOver = true;
	bVictory = bInVictory;
	EndReason = Reason;
	CloseAriaTerminal();
	if (RecConsole)
	{
		CloseRecConsole();
	}
	UE_LOG(LogMarsSurvival, Log, TEXT("MISSION %s: %s"), bVictory ? TEXT("SUCCESS") : TEXT("FAILURE"), *Reason);
	OnMissionEnded.Broadcast(bVictory, Reason);
	EndMenuDelay = 6.0f;
}

// ----------------------------------------------------------------------------
// Pause menu, save / load
// ----------------------------------------------------------------------------

void AMarsGameMode::ToggleInventory()
{
	if (Splash || Briefing || PauseMenu || bMissionOver)
	{
		return;
	}
	if (InventoryScreen)
	{
		CloseInventory();
		return;
	}
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	if (!PC || !Cast<AMarsCharacter>(PC->GetPawn()))
	{
		return;
	}
	InventoryScreen = CreateWidget<UMarsInventoryWidget>(PC, UMarsInventoryWidget::StaticClass());
	if (!InventoryScreen)
	{
		return;
	}
	InventoryScreen->OnClosed.AddUObject(this, &AMarsGameMode::CloseInventory);
	InventoryScreen->AddToViewport(115);
	FInputModeUIOnly Mode;
	Mode.SetWidgetToFocus(InventoryScreen->TakeWidget());
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::LockAlways);
	PC->SetInputMode(Mode);
	PC->bShowMouseCursor = true;
	UGameplayStatics::SetGamePaused(this, true);
}

void AMarsGameMode::CloseInventory()
{
	if (InventoryScreen)
	{
		InventoryScreen->RemoveFromParent();
		InventoryScreen = nullptr;
	}
	UGameplayStatics::SetGamePaused(this, false);
	if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
	{
		PC->SetInputMode(FInputModeGameOnly());
		PC->bShowMouseCursor = false;
	}
}

bool AMarsGameMode::IsPanelOpen() const
{
	return Splash || Briefing || PauseMenu || InventoryScreen || RecConsole || AriaTerminal || Epilogue || CctvScreen || Minigame;
}

void AMarsGameMode::RestoreGameInput()
{
	if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
	{
		if (!IsPanelOpen())
		{
			PC->SetInputMode(FInputModeGameOnly());
			PC->bShowMouseCursor = false;
		}
		if (AMarsHUD* Hud = Cast<AMarsHUD>(PC->GetHUD()))
		{
			Hud->SetHUDVisible(true);
		}
	}
}

void AMarsGameMode::UpdateInterruptGuard()
{
	AMarsCharacter* Player = Cast<AMarsCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	const bool bLiveScreen = Minigame || CctvScreen || AriaTerminal || RecConsole;
	if (!bLiveScreen || !Player || PauseMenu || InventoryScreen)
	{
		bGuardArmed = false;
		return;
	}
	const UPlayerBiometricsComponent* Bio = Player->GetBiometrics();
	const float Dose = Bio ? Bio->CurrentDoseRateMsvPerHour : 0.0f;
	const UMarsSolarStormManager* Storm = UMarsSolarStormManager::Get(this);
	const bool bStorm = Storm && Storm->IsThreat();
	if (!bGuardArmed)
	{
		// Baseline at the moment the screen opened: a storm that is already raging, or a hot room you chose to work
		// in, does not throw you out - only something new does.
		bGuardArmed = true;
		bGuardStorm = bStorm;
		GuardDose = Dose;
		return;
	}
	GuardDose = FMath::Min(GuardDose, Dose);
	bGuardStorm = bGuardStorm && bStorm;

	FString Reason;
	if (Player->IsDead())
	{
		InterruptPanels(FString());
		return;
	}
	if (bStorm && !bGuardStorm)
	{
		Reason = TEXT("SOLAR STORM WARNING - GET TO THE SHELTER");
	}
	else if (Dose > FMath::Max(GuardDose * 3.0f, GuardDose + 5.0f))
	{
		Reason = FString::Printf(TEXT("RADIATION SPIKE - %.0f mSv/h"), Dose);
	}
	else
	{
		const FVector Eye = Player->GetActorLocation();
		for (TActorIterator<AHallucinationPhantom> It(GetWorld()); It; ++It)
		{
			if (It->IsMenacing(Eye, 450.0f))
			{
				Reason = TEXT("MOVEMENT RIGHT BEHIND YOU");
				break;
			}
		}
	}
	if (!Reason.IsEmpty())
	{
		InterruptPanels(Reason);
	}
}

void AMarsGameMode::InterruptPanels(const FString& Reason)
{
	bGuardArmed = false;
	if (Minigame)
	{
		FinishMinigame(false);
	}
	if (CctvScreen)
	{
		CloseCctv();
	}
	if (AriaTerminal)
	{
		CloseAriaTerminal();
	}
	if (RecConsole)
	{
		CloseRecConsole();
	}
	RestoreGameInput();
	if (Reason.IsEmpty())
	{
		return;
	}
	UE_LOG(LogMarsSurvival, Log, TEXT("Screen interrupted: %s"), *Reason);
	if (AMarsCharacter* Player = Cast<AMarsCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
	{
		Player->ShowNotification(FText::FromString(Reason + TEXT("  //  YOU PULL BACK FROM THE PANEL")), 3.5f);
		Player->AddViewImpulse(1.6f, -1.2f);
		if (UMarsAudioManager* Audio = Player->GetAudioManager())
		{
			Audio->PlaySwitchClick(2);
			Audio->PlayUIBeep(0.6f);
		}
	}
}

void AMarsGameMode::OpenCctv(AMarsCctvBank* Bank)
{
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	if (!Bank || !PC || IsPanelOpen() || bMissionOver)
	{
		return;
	}
	CctvScreen = CreateWidget<UMarsCctvWidget>(PC, UMarsCctvWidget::StaticClass());
	if (!CctvScreen)
	{
		return;
	}
	CctvScreen->OnClosed.AddUObject(this, &AMarsGameMode::CloseCctv);
	CctvScreen->AddToViewport(111);
	CctvScreen->SetBank(Bank);
	if (AMarsHUD* Hud = Cast<AMarsHUD>(PC->GetHUD()))
	{
		Hud->SetMapOpen(false);
		Hud->SetHUDVisible(false);
	}
	FInputModeUIOnly Mode;
	Mode.SetWidgetToFocus(CctvScreen->TakeWidget());
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::LockAlways);
	PC->SetInputMode(Mode);
	PC->bShowMouseCursor = true;
}

void AMarsGameMode::CloseCctv()
{
	if (!CctvScreen)
	{
		return;
	}
	CctvScreen->RemoveFromParent();
	CctvScreen = nullptr;
	RestoreGameInput();
}

void AMarsGameMode::OpenMinigame(EMarsMinigame Game, const FString& Title, TFunction<void(bool)> OnDone)
{
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	if (!PC || IsPanelOpen() || bMissionOver)
	{
		return;
	}
	Minigame = CreateWidget<UMarsMinigameWidget>(PC, UMarsMinigameWidget::StaticClass());
	if (!Minigame)
	{
		return;
	}
	MinigameDone = MoveTemp(OnDone);
	Minigame->Setup(Game, Title);
	Minigame->SetAutoPlay(FParse::Param(FCommandLine::Get(), TEXT("AutoMinigame")));
	Minigame->OnFinished.AddUObject(this, &AMarsGameMode::FinishMinigame);
	Minigame->AddToViewport(113);
	if (AMarsHUD* Hud = Cast<AMarsHUD>(PC->GetHUD()))
	{
		Hud->SetMapOpen(false);
	}
	FInputModeUIOnly Mode;
	Mode.SetWidgetToFocus(Minigame->TakeWidget());
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::LockAlways);
	PC->SetInputMode(Mode);
	PC->bShowMouseCursor = true;
}

void AMarsGameMode::FinishMinigame(bool bSuccess)
{
	if (Minigame)
	{
		Minigame->RemoveFromParent();
		Minigame = nullptr;
	}
	RestoreGameInput();
	TFunction<void(bool)> Done = MoveTemp(MinigameDone);
	MinigameDone = nullptr;
	if (Done)
	{
		Done(bSuccess);
	}
}

void AMarsGameMode::OpenAriaTerminal()
{
	if (IsPanelOpen() || bMissionOver)
	{
		return;
	}
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	if (!PC || !PC->GetPawn())
	{
		return;
	}
	AriaTerminal = CreateWidget<UMarsAriaTerminalWidget>(PC, UMarsAriaTerminalWidget::StaticClass());
	if (!AriaTerminal)
	{
		return;
	}
	AriaTerminal->OnClosed.AddUObject(this, &AMarsGameMode::CloseAriaTerminal);
	AriaTerminal->AddToViewport(110);
	if (AMarsHUD* Hud = Cast<AMarsHUD>(PC->GetHUD()))
	{
		Hud->SetMapOpen(false);
	}
	FInputModeUIOnly Mode;
	Mode.SetWidgetToFocus(AriaTerminal->TakeWidget());
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::LockAlways);
	PC->SetInputMode(Mode);
	PC->bShowMouseCursor = true;   // the quick-reply chips are clickable
}

void AMarsGameMode::CloseAriaTerminal()
{
	if (!AriaTerminal)
	{
		return;
	}
	AriaTerminal->RemoveFromParent();
	AriaTerminal = nullptr;
	if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
	{
		if (!PauseMenu && !Epilogue)
		{
			PC->SetInputMode(FInputModeGameOnly());
			PC->bShowMouseCursor = false;
		}
	}
}

void AMarsGameMode::ShowEpilogue()
{
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	if (!PC || Epilogue)
	{
		return;
	}
	bEpilogueShown = true;
	Epilogue = CreateWidget<UMarsEpilogueWidget>(PC, UMarsEpilogueWidget::StaticClass());
	if (!Epilogue)
	{
		ShowPauseMenu(true);
		return;
	}
	Epilogue->OnFinished.AddUObject(this, &AMarsGameMode::FinishEpilogue);
	Epilogue->AddToViewport(118);
	if (AMarsHUD* Hud = Cast<AMarsHUD>(PC->GetHUD()))
	{
		Hud->SetHUDVisible(false);
	}
	FInputModeUIOnly Mode;
	Mode.SetWidgetToFocus(Epilogue->TakeWidget());
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::LockAlways);
	PC->SetInputMode(Mode);
	PC->bShowMouseCursor = false;
	// The world holds still while the story is told (music and A.R.I.A.'s voice keep playing).
	UGameplayStatics::SetGamePaused(this, true);
}

void AMarsGameMode::FinishEpilogue()
{
	if (Epilogue)
	{
		Epilogue->RemoveFromParent();
		Epilogue = nullptr;
	}
	ShowPauseMenu(true);
}

void AMarsGameMode::DevShowEpilogue()
{
	if (!bMissionOver)
	{
		EndMission(true, TEXT("QUANTUM LINK ESTABLISHED. EARTH ACKNOWLEDGES. RESCUE ASSET DISPATCHED."));
	}
	EndMenuDelay = 0.05f;
}

void AMarsGameMode::OpenRecConsole()
{
	if (IsPanelOpen() || bMissionOver)
	{
		return;
	}
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	if (!PC || !Cast<AMarsCharacter>(PC->GetPawn()))
	{
		return;
	}
	RecConsole = CreateWidget<UMarsArcadeWidget>(PC, UMarsArcadeWidget::StaticClass());
	if (!RecConsole)
	{
		return;
	}
	RecConsole->OnClosed.AddUObject(this, &AMarsGameMode::CloseRecConsole);
	RecConsole->AddToViewport(112);
	if (AMarsHUD* Hud = Cast<AMarsHUD>(PC->GetHUD()))
	{
		Hud->SetMapOpen(false);
		Hud->SetHUDVisible(false); // the cabinet screen fills your view
	}
	FInputModeUIOnly Mode;
	Mode.SetWidgetToFocus(RecConsole->TakeWidget());
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::LockAlways);
	PC->SetInputMode(Mode);
	PC->bShowMouseCursor = false;
}

void AMarsGameMode::CloseRecConsole()
{
	if (RecConsole)
	{
		RecConsole->RemoveFromParent();
		RecConsole = nullptr;
	}
	if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
	{
		PC->SetInputMode(FInputModeGameOnly());
		PC->bShowMouseCursor = false;
		if (AMarsHUD* Hud = Cast<AMarsHUD>(PC->GetHUD()))
		{
			Hud->SetHUDVisible(true);
		}
	}
}

void AMarsGameMode::TogglePauseMenu()
{
	if (Splash || Briefing)
	{
		return;
	}
	if (InventoryScreen)
	{
		CloseInventory();
		return;
	}
	if (RecConsole)
	{
		CloseRecConsole();
		return;
	}
	if (AriaTerminal)
	{
		CloseAriaTerminal();
		return;
	}
	if (CctvScreen)
	{
		CloseCctv();
		return;
	}
	if (Minigame)
	{
		FinishMinigame(false);
		return;
	}
	if (Epilogue)
	{
		return;
	}
	if (PauseMenu)
	{
		if (!bMissionOver)
		{
			HidePauseMenu();
		}
		return;
	}
	ShowPauseMenu(bMissionOver);
}

void AMarsGameMode::ShowPauseMenu(bool bMissionOverMode)
{
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	if (!PC || PauseMenu)
	{
		return;
	}
	PauseMenu = CreateWidget<UMarsPauseMenuWidget>(PC, UMarsPauseMenuWidget::StaticClass());
	if (!PauseMenu)
	{
		return;
	}
	PauseMenu->Setup(bMissionOverMode);
	PauseMenu->OnAction.AddUObject(this, &AMarsGameMode::HandlePauseAction);
	PauseMenu->AddToViewport(120);
	if (AMarsHUD* Hud = Cast<AMarsHUD>(PC->GetHUD()))
	{
		Hud->SetHUDVisible(false);
	}

	FInputModeUIOnly Mode;
	Mode.SetWidgetToFocus(PauseMenu->TakeWidget());
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::LockAlways);
	PC->SetInputMode(Mode);
	PC->bShowMouseCursor = true;
	UGameplayStatics::SetGamePaused(this, true);
}

void AMarsGameMode::HidePauseMenu()
{
	if (PauseMenu)
	{
		PauseMenu->RemoveFromParent();
		PauseMenu = nullptr;
	}
	UGameplayStatics::SetGamePaused(this, false);
	if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
	{
		PC->SetInputMode(FInputModeGameOnly());
		PC->bShowMouseCursor = false;
		if (AMarsHUD* Hud = Cast<AMarsHUD>(PC->GetHUD()))
		{
			Hud->SetHUDVisible(true);
		}
	}
	FMarsUserSettings::Get().Apply(GetWorld());
}

void AMarsGameMode::ReloadLevel(const FString& Options)
{
	UGameplayStatics::SetGamePaused(this, false);
	UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)), true, Options);
}

void AMarsGameMode::HandlePauseAction(EMarsPauseAction Action)
{
	switch (Action)
	{
	case EMarsPauseAction::Resume:
		HidePauseMenu();
		break;
	case EMarsPauseAction::LoadLastSave:
	{
		const FString Slot = UMarsSaveGame::MostRecentSlot();
		if (!Slot.IsEmpty())
		{
			ReloadLevel(FString::Printf(TEXT("MarsLoad=%s"), *Slot));
		}
		break;
	}
	case EMarsPauseAction::Restart:
		ReloadLevel(TEXT("MarsRestart"));
		break;
	case EMarsPauseAction::QuitToMenu:
		ReloadLevel(FString());
		break;
	case EMarsPauseAction::QuitToDesktop:
		if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
		{
			PC->ConsoleCommand(TEXT("quit"));
		}
		break;
	case EMarsPauseAction::ContinueFreeRoam:
		StartFreeRoam();
		break;
	}
}

void AMarsGameMode::StartFreeRoam()
{
	// The campaign is won; the station, the rover and the valley stay open indefinitely.
	bMissionOver = false;
	EndMenuDelay = -1.0f;
	HidePauseMenu();
	if (UMarsNarrativeDirector* Story = UMarsNarrativeDirector::Get(this))
	{
		Story->StartFreeRoam();
	}
	SaveCheckpoint(TEXT("FREE ROAM"));
}

void AMarsGameMode::SaveCheckpoint(const FString& Label)
{
	CheckpointTimer = 0.0f;
	if (UMarsSaveGame::SaveWorld(GetWorld(), UMarsSaveGame::CheckpointSlot, Label))
	{
		if (AMarsCharacter* Player = Cast<AMarsCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
		{
			Player->ShowNotification(FText::FromString(TEXT("CHECKPOINT SAVED")), 2.0f);
		}
	}
}

void AMarsGameMode::ApplySaveSlot(const FString& Slot)
{
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	const UMarsSaveGame* Save = UMarsSaveGame::LoadSlot(Slot);
	if (!Save || !PC)
	{
		UE_LOG(LogMarsSurvival, Warning, TEXT("No save in slot '%s' - starting a new mission."), *Slot);
		UGameplayStatics::SetGamePaused(this, false);
		if (PC)
		{
			PC->SetInputMode(FInputModeGameOnly());
			PC->bShowMouseCursor = false;
		}
		StartOpeningSequence();
		return;
	}

	// The shuttle left long ago.
	TArray<AMarsShuttle*> Shuttles;
	for (TActorIterator<AMarsShuttle> It(GetWorld()); It; ++It)
	{
		Shuttles.Add(*It);
	}
	for (AMarsShuttle* S : Shuttles)
	{
		S->Destroy();
	}

	Save->ApplyToWorld(GetWorld());
	GetWorld()->SpawnActor<AMarsWaypointTrail>(AMarsWaypointTrail::StaticClass(), FTransform::Identity);
	RemainingSeconds = Save->RemainingSeconds > 0.0f ? Save->RemainingSeconds : RemainingSeconds;
	CheckpointTimer = 0.0f;

	UGameplayStatics::SetGamePaused(this, false);
	PC->SetInputMode(FInputModeGameOnly());
	PC->bShowMouseCursor = false;
	if (AMarsHUD* Hud = Cast<AMarsHUD>(PC->GetHUD()))
	{
		Hud->SetHUDVisible(true);
	}
	if (AMarsCharacter* Player = Cast<AMarsCharacter>(PC->GetPawn()))
	{
		if (UMarsAudioManager* Audio = Player->GetAudioManager())
		{
			Audio->StopMusic(2.0f);
		}
		Player->ShowNotification(FText::FromString(FString::Printf(TEXT("MISSION LOG RESTORED  //  %s"), *Save->Label)), 3.5f);
	}
}
