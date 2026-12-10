#include "Stations/MarsCctvBank.h"

#include "Audio/MarsAudioManager.h"
#include "Base/MarsBaseModule.h"
#include "Core/MarsGameMode.h"
#include "Vehicles/MarsTrackedRover.h"
#include "EngineUtils.h"
#include "Core/MarsNarrativeDirector.h"
#include "Hallucination/HallucinationPhantom.h"
#include "Player/MarsCharacter.h"
#include "Player/PlayerBiometricsComponent.h"
#include "Props/MarsPropBuilder.h"
#include "World/MarsStationSubsystem.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"

AMarsCctvBank::AMarsCctvBank()
{
	StationName = TEXT("SECURITY // CCTV");
	PropKind = EMarsPropKind::CctvBank;
	ConsoleSize = FVector(60.0f, 200.0f, 110.0f);
	ScreenOffset = FVector(34.0f, 0.0f, 228.0f);
	ScreenTextSize = 3.4f;
	ScreenGlow->SetLightColor(ScreenSpill(FLinearColor(0.4f, 0.9f, 0.6f)));
}

void AMarsCctvBank::BeginPlay()
{
	Super::BeginPlay();
	SetupFeeds();
}

void AMarsCctvBank::SetupFeeds()
{
	const UMarsStationSubsystem* Station = GetWorld()->GetSubsystem<UMarsStationSubsystem>();
	if (!Station)
	{
		return;
	}
	struct FWant { const TCHAR* Match; const TCHAR* Label; };
	// The first four also drive the physical monitors in Command. CAM-05 watches the vehicle bay outside.
	const FWant Wanted[] = { { TEXT("AIRLOCK"), TEXT("CAM-01  AIRLOCK") }, { TEXT("J-2"), TEXT("CAM-02  CORRIDOR A (J-2)") },
							 { TEXT("BIO-DOME"), TEXT("CAM-03  BIO-DOME") }, { TEXT("STORAGE"), TEXT("CAM-04  ENGINEERING") },
							 { TEXT("#PAD"), TEXT("CAM-05  EXTERIOR PAD") }, { TEXT("XENO"), TEXT("CAM-06  XENOLAB") } };
	UMaterialInterface* ScreenMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/MarsSurvival/Materials/M_CctvScreen.M_CctvScreen"));

	TArray<UStaticMeshComponent*> Meshes;
	GetComponents<UStaticMeshComponent>(Meshes);
	for (const FWant& Want : Wanted)
	{
		if (FString(Want.Match) == TEXT("#PAD"))
		{
			// Exterior camera on a mast by the airlock, looking down at the rover's charging pad.
			for (TActorIterator<AMarsTrackedRover> It(GetWorld()); It; ++It)
			{
				PadLocation = It->DockLocation.IsNearlyZero() ? It->GetActorLocation() : It->DockLocation;
				const AMarsBaseModule* Lock = nullptr;
				for (AMarsBaseModule* M : Station->GetModules())
				{
					if (M && M->GetModuleName().Contains(TEXT("AIRLOCK")))
					{
						Lock = M;
						break;
					}
				}
				const FVector Toward = Lock ? (Lock->GetActorLocation() - PadLocation).GetSafeNormal2D() : FVector::ForwardVector;
				const FVector CamWorld = PadLocation + Toward * 1100.0f + FVector(0, 0, 620.0f);
				// Mounted on a floodlight mast just behind the lens.
				const FVector MastAt = FVector(CamWorld.X, CamWorld.Y, PadLocation.Z - 10.0f) + Toward * 30.0f;
				const FTransform MastXf(FRotator(0.0f, (-Toward).Rotation().Yaw, 0.0f), MastAt);
				if (AMarsPropBuilder* Mast = GetWorld()->SpawnActorDeferred<AMarsPropBuilder>(AMarsPropBuilder::StaticClass(), MastXf, this))
				{
					Mast->Kind = EMarsPropKind::FloodlightMast;
					Mast->bCollision = true;
					Mast->FinishSpawning(MastXf);
					CameraProps.Add(Mast);
				}
				AddFeed(CamWorld, (PadLocation - CamWorld).Rotation(), nullptr, Want.Label, Meshes, ScreenMat);
				break;
			}
			continue;
		}
		AMarsBaseModule* Module = nullptr;
		for (AMarsBaseModule* M : Station->GetModules())
		{
			if (M && M->GetModuleName().Contains(Want.Match))
			{
				Module = M;
				break;
			}
		}
		if (!Module)
		{
			continue;
		}
		// Ceiling-corner camera looking down the compartment.
		const FVector RS = Module->RoomSize;
		const FTransform Xf = Module->GetActorTransform();
		const FVector CamLocal(-RS.X * 0.5f + 45.0f, RS.Y * 0.5f - 45.0f, RS.Z - 45.0f);
		const FVector CamWorld = Xf.TransformPosition(CamLocal);
		const FVector LookWorld = Xf.TransformPosition(FVector(RS.X * 0.3f, -RS.Y * 0.15f, 60.0f));
		AddFeed(CamWorld, (LookWorld - CamWorld).Rotation(), Module, Want.Label, Meshes, ScreenMat);
	}
	// Housings are never rendered into any feed.
	for (USceneCaptureComponent2D* Cap : Captures)
	{
		for (AActor* Housing : CameraProps)
		{
			Cap->HiddenActors.Add(Housing);
		}
	}
	bFeedsReady = Captures.Num() > 0;
}

void AMarsCctvBank::AddFeed(const FVector& CamWorld, const FRotator& CamRot, AActor* Module, const FString& Label, TArray<UStaticMeshComponent*>& Meshes, UMaterialInterface* ScreenMat)
{
	{
		UTextureRenderTarget2D* RT = UKismetRenderingLibrary::CreateRenderTarget2D(this, 320, 180, RTF_RGBA8);
		USceneCaptureComponent2D* Cap = NewObject<USceneCaptureComponent2D>(this);
		Cap->SetupAttachment(GetRootComponent());
		Cap->SetUsingAbsoluteLocation(true);
		Cap->SetUsingAbsoluteRotation(true);
		Cap->RegisterComponent();
		// The lens sits ~20 cm in front of the housing origin: capture from just past it, otherwise the
		// housing's own lens ring frames every feed as a black circle.
		Cap->SetWorldLocationAndRotation(CamWorld + CamRot.Vector() * 32.0f, CamRot);
		Cap->FOVAngle = 100.0f;
		Cap->TextureTarget = RT;
		Cap->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
		Cap->bCaptureEveryFrame = false;
		Cap->bCaptureOnMovement = false;
		// Flat CCTV image: no lens vignette / bloom / auto-exposure pumping from the world's post-process.
		FPostProcessSettings& CapPP = Cap->PostProcessSettings;
		CapPP.bOverride_VignetteIntensity = true;
		CapPP.VignetteIntensity = 0.0f;
		CapPP.bOverride_BloomIntensity = true;
		CapPP.BloomIntensity = 0.0f;
		CapPP.bOverride_LensFlareIntensity = true;
		CapPP.LensFlareIntensity = 0.0f;
		CapPP.bOverride_MotionBlurAmount = true;
		CapPP.MotionBlurAmount = 0.0f;
		CapPP.bOverride_AutoExposureMinBrightness = true;
		CapPP.AutoExposureMinBrightness = 1.0f;
		CapPP.bOverride_AutoExposureMaxBrightness = true;
		CapPP.AutoExposureMaxBrightness = 1.0f;
		Cap->PostProcessBlendWeight = 1.0f;
		if (Module)
		{
			// A ceiling-corner camera shouldn't spend half its frame on whatever is bolted next to it: leave out
			// props and fittings within a couple of metres of the lens (racks, lamps, machines). Computed once,
			// at start-up, so the creature and the crew member are never hidden.
			const FVector Lens = CamWorld + CamRot.Vector() * 32.0f;
			for (TActorIterator<AActor> It(GetWorld()); It; ++It)
			{
				AActor* Near = *It;
				if (Near == Module || Near == this || Near->IsA<APawn>() || Near->IsA<AHallucinationPhantom>())
				{
					continue;
				}
				FVector Origin;
				FVector Extent;
				Near->GetActorBounds(true, Origin, Extent);
				if (Extent.IsNearlyZero() || Extent.GetMax() > 600.0f)
				{
					continue;
				}
				if (FBox(Origin - Extent, Origin + Extent).ComputeSquaredDistanceToPoint(Lens) < FMath::Square(170.0f))
				{
					Cap->HiddenActors.Add(Near);
				}
			}
			TArray<UPrimitiveComponent*> Fittings;
			Module->GetComponents<UPrimitiveComponent>(Fittings);
			for (UPrimitiveComponent* Part : Fittings)
			{
				const FBox Box = Part->Bounds.GetBox();
				if (Box.GetExtent().GetMax() < 150.0f && Box.ComputeSquaredDistanceToPoint(Lens) < FMath::Square(120.0f))
				{
					Cap->HideComponent(Part);
				}
			}
		}
		Captures.Add(Cap);
		Targets.Add(RT);
		FeedModules.Add(Module);
		FeedNames.Add(Label);
		Static.Add(0.15f);

		// Visible camera housing.
		const FTransform PropXf(CamRot, CamWorld);
		if (AMarsPropBuilder* CamProp = GetWorld()->SpawnActorDeferred<AMarsPropBuilder>(AMarsPropBuilder::StaticClass(), PropXf, this))
		{
			CamProp->Kind = EMarsPropKind::SecurityCamera;
			CamProp->bCollision = false;
			CamProp->FinishSpawning(PropXf);
			CameraProps.Add(CamProp);
		}

		// Bind the matching monitor.
		const FName Tag(*FString::Printf(TEXT("Screen%d"), Screens.Num()));
		for (UStaticMeshComponent* M : Meshes)
		{
			if (M->ComponentHasTag(Tag) && ScreenMat)
			{
				UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(ScreenMat, M);
				MID->SetTextureParameterValue(TEXT("Feed"), RT);
				MID->SetScalarParameterValue(TEXT("Static"), 0.15f);
				M->SetMaterial(0, MID);
				Screens.Add(MID);
				break;
			}
		}
		if (Screens.Num() < Captures.Num())
		{
			Screens.Add(nullptr);
		}
	}
}

int32 AMarsCctvBank::FindFeed(const TCHAR* Match) const
{
	for (int32 i = 0; i < FeedNames.Num(); ++i)
	{
		const AMarsBaseModule* Module = FeedModules.IsValidIndex(i) ? Cast<AMarsBaseModule>(FeedModules[i].Get()) : nullptr;
		if (FeedNames[i].Contains(Match) || (Module && Module->GetModuleName().Contains(Match)))
		{
			return i;
		}
	}
	return 0;
}

float AMarsCctvBank::GetViewerSeverity() const
{
	const AMarsCharacter* Player = Cast<AMarsCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	const UPlayerBiometricsComponent* Bio = Player ? Player->GetBiometrics() : nullptr;
	return Bio ? FMath::Max(Bio->GetNeglect01(), Bio->NarrativeEscalation * 0.6f) : 0.0f;
}

int32 AMarsCctvBank::OnFeedSwitched(int32 Feed)
{
	if (!Captures.IsValidIndex(Feed))
	{
		return 0;
	}
	Static[Feed] = FMath::Max(Static[Feed], 0.7f); // switching tears the picture
	if (Captures[Feed])
	{
		Captures[Feed]->CaptureScene();
	}
	const float Severity = GetViewerSeverity();
	const double Now = GetWorld()->GetTimeSeconds();
	if (Severity < 0.25f || Now - LastScare < 22.0)
	{
		return 0;
	}
	if (FMath::FRand() > 0.12f + 0.5f * Severity)
	{
		return 0;
	}
	LastScare = Now;
	if (Severity >= 0.5f && FMath::FRand() < 0.4f)
	{
		Static[Feed] = 1.0f;
		return 2; // it darts across the frame (drawn by the monitor in the static)
	}
	SpawnFeedGhost(Feed); // it is standing there, looking up at the lens
	return 1;
}

void AMarsCctvBank::SpawnFeedGhost(int32 Feed)
{
	if (!Captures.IsValidIndex(Feed) || !FeedModules.IsValidIndex(Feed))
	{
		return;
	}
	const AMarsBaseModule* Module = Cast<AMarsBaseModule>(FeedModules[Feed].Get());
	// Mid-room, ~4 m from the lens: big enough to read on a low-res feed, far enough to be uncanny.
	// Outside: standing on the pad, a few metres from the rover.
	FVector Where = PadLocation + FVector(FMath::FRandRange(-350.0f, 350.0f), FMath::FRandRange(-350.0f, 350.0f), 0.0f);
	if (Module)
	{
		Where = Module->GetActorTransform().TransformPosition(FVector(-Module->RoomSize.X * 0.1f, Module->RoomSize.Y * 0.05f, 0.0f));
	}
	else if (PadLocation.IsNearlyZero())
	{
		return;
	}
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (AHallucinationPhantom* Ghost = GetWorld()->SpawnActor<AHallucinationPhantom>(AHallucinationPhantom::StaticClass(), Where, FRotator::ZeroRotator, P))
	{
		Ghost->InitFeedGhost(Captures[Feed]->GetComponentLocation(), FMath::FRandRange(5.0f, 8.0f));
		UE_LOG(LogTemp, Log, TEXT("CCTV feed ghost on %s"), FeedNames.IsValidIndex(Feed) ? *FeedNames[Feed] : TEXT("?"));
	}
	Static[Feed] = 1.0f; // burst of static as it "arrives"
}

void AMarsCctvBank::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!bFeedsReady)
	{
		return;
	}
	const APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
	const AMarsCharacter* Player = Cast<AMarsCharacter>(Pawn);
	const bool bNear = Pawn && FVector::Dist(Pawn->GetActorLocation(), GetActorLocation()) < 2500.0f;
	if (!bNear)
	{
		return; // feeds freeze when nobody watches (and cost nothing)
	}

	// The feed on the full-screen monitor runs at ~15 fps; the wall monitors round-robin at a few fps. Never two
	// scene captures in one frame (that frame would take twice as long: a visible hitch every few frames); a wall
	// monitor that loses the race simply waits for the next frame.
	bool bCapturedThisFrame = false;
	if (Captures.IsValidIndex(FullscreenFeed))
	{
		FullscreenTimer -= DeltaTime;
		if (FullscreenTimer <= 0.0f)
		{
			FullscreenTimer = 0.066f;
			if (Captures[FullscreenFeed])
			{
				Captures[FullscreenFeed]->CaptureScene();
				bCapturedThisFrame = true;
			}
		}
	}
	CaptureTimer -= DeltaTime;
	if (CaptureTimer <= 0.0f && !bCapturedThisFrame)
	{
		CaptureTimer = Captures.IsValidIndex(FullscreenFeed) ? 0.25f : 0.06f;
		NextCapture = (NextCapture + 1) % Captures.Num();
		if (Captures[NextCapture])
		{
			Captures[NextCapture]->CaptureScene();
		}
	}

	// Static: baseline hiss, spikes with infection, bursts when a ghost arrives.
	const UPlayerBiometricsComponent* Bio = Player ? Player->GetBiometrics() : nullptr;
	const float Severity = Bio ? FMath::Max(Bio->GetNeglect01(), Bio->NarrativeEscalation * 0.6f) : 0.0f;
	for (int32 i = 0; i < Static.Num(); ++i)
	{
		const float Base = 0.06f + 0.3f * Severity * (FMath::FRand() < 0.04f * (1.0f + 4.0f * Severity) ? 1.0f : 0.0f);
		Static[i] = FMath::Max(Base, Static[i] - DeltaTime * 1.6f);
		if (Screens.IsValidIndex(i) && Screens[i])
		{
			Screens[i]->SetScalarParameterValue(TEXT("Static"), Static[i]);
		}
	}

	// The thing in the corridor.
	if (Severity >= 0.3f)
	{
		GhostTimer -= DeltaTime;
		if (GhostTimer <= 0.0f)
		{
			GhostTimer = FMath::Lerp(40.0f, 12.0f, FMath::Clamp((Severity - 0.3f) / 0.7f, 0.0f, 1.0f)) * FMath::FRandRange(0.7f, 1.3f);
			const int32 Feed = FMath::RandRange(0, Captures.Num() - 1);
			SpawnFeedGhost(Feed);
			if (Player && Player->GetAudioManager())
			{
				Player->GetAudioManager()->PlayWetClicks(GetActorLocation());
			}
		}
	}
}

void AMarsCctvBank::Interact_Implementation(AMarsCharacter* C)
{
	if (!C || FeedNames.Num() == 0)
	{
		return;
	}
	Beep(C, 1.1f);
	// Sit at the console: the full-screen security monitor.
	if (AMarsGameMode* GM = GetWorld()->GetAuthGameMode<AMarsGameMode>())
	{
		GM->OpenCctv(this);
	}
}

FText AMarsCctvBank::GetInteractionPrompt_Implementation(AMarsCharacter* C) const
{
	return FText::FromString(TEXT("[E] Security monitor - watch the cameras"));
}

FString AMarsCctvBank::GetScreenText() const
{
	return FString::Printf(TEXT("SECURITY // CCTV\n%s"), FeedNames.IsValidIndex(SelectedFeed) ? *FeedNames[SelectedFeed] : TEXT("NO SIGNAL"));
}
