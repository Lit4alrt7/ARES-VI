#include "World/MarsVentHatch.h"

#include "MarsSurvival.h"
#include "Audio/MarsAudioManager.h"
#include "Base/MarsBaseModule.h"
#include "Core/MarsHints.h"
#include "Equipment/MarsImpactFX.h"
#include "Hallucination/HallucinationPhantom.h"
#include "Items/MarsInventoryComponent.h"
#include "Player/MarsCharacter.h"
#include "Player/PlayerBiometricsComponent.h"
#include "Props/MarsPropBuilder.h"
#include "World/MarsEnvironmentSubsystem.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	const FLinearColor VhSteel(0.36f, 0.37f, 0.39f);
	const FLinearColor VhDark(0.07f, 0.075f, 0.08f);
	const FLinearColor VhHull(0.5f, 0.51f, 0.53f);
	const FLinearColor VhYellow(0.9f, 0.7f, 0.1f);
	const FLinearColor VhChrome(0.74f, 0.75f, 0.77f);
	const FLinearColor VhReady(0.15f, 1.0f, 0.35f);
	const FLinearColor VhOpen(1.0f, 0.62f, 0.12f);
	const FLinearColor VhFault(1.0f, 0.08f, 0.05f);
	const FRotator VhAlongX(90.0f, 0.0f, 0.0f);
	const FRotator VhAlongY(0.0f, 0.0f, 90.0f);

	/** Ambush already used in this world (the first one is scripted, later ones are rarer). */
	TWeakObjectPtr<UWorld> GVentAmbushWorld;
}

AMarsVentHatch::AMarsVentHatch()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.0f;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	Blocker = CreateDefaultSubobject<UBoxComponent>(TEXT("Blocker"));
	Blocker->SetupAttachment(GetRootComponent());
	Blocker->SetCollisionProfileName(TEXT("BlockAll"));
	Blocker->SetCanEverAffectNavigation(false);
	Blocker->SetHiddenInGame(true);
}

void AMarsVentHatch::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	Build();
}

AMarsCharacter* AMarsVentHatch::Player() const
{
	return Cast<AMarsCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
}

void AMarsVentHatch::Build()
{
	using S = EMarsPropShape;
	USceneComponent* R = GetRootComponent();
	Lamps.Reset();
	ButtonCaps.SetNum(2);
	const float W = Opening.X, H = Opening.Y;
	const float XIn = InnerDepth, XOut = -OuterDepth;
	const float D = XIn - XOut, Xc = (XIn + XOut) * 0.5f;
	auto P = [](USceneComponent* Parent, S Shape, const FVector& L, const FVector& Sz, const FRotator& Rot, const FLinearColor& C, float E = 0.0f, bool bCol = false)
	{
		return AMarsPropBuilder::AddPart(Parent, Shape, L, Sz, Rot, C, E, bCol, TEXT("NoDetail"));
	};

	// Sleeve lining the opening through both walls: a ribbed sill, side liners and a header, so the hole reads as a
	// fitted hatchway rather than a cut in the wall. (Visual only - the walls themselves collide.)
	P(R, S::Box, FVector(Xc, 0, 0.8f), FVector(D, W, 1.6f), FRotator::ZeroRotator, VhSteel);
	for (int32 k = 0; k < 6; ++k)
	{
		P(R, S::Box, FVector(XOut + D * (k + 0.5f) / 6.0f, 0, 1.9f), FVector(1.2f, W - 8.0f, 0.6f), FRotator::ZeroRotator, VhDark);
	}
	for (const float Side : { -1.0f, 1.0f })
	{
		P(R, S::Box, FVector(Xc, Side * (W * 0.5f - 1.2f), H * 0.5f), FVector(D, 2.4f, H), FRotator::ZeroRotator, VhHull);
	}
	P(R, S::Box, FVector(Xc, 0, H - 1.2f), FVector(D, W, 2.4f), FRotator::ZeroRotator, VhHull);

	// Hazard bezels on both faces: yellow frame, black chevrons on the uprights.
	for (const float Face : { XOut - 1.0f, XIn + 1.0f })
	{
		const float Out = Face < Xc ? -1.0f : 1.0f;
		P(R, S::Box, FVector(Face, 0, H + 3.5f), FVector(2.0f, W + 14.0f, 7.0f), FRotator::ZeroRotator, VhYellow);
		for (const float Side : { -1.0f, 1.0f })
		{
			P(R, S::Box, FVector(Face, Side * (W * 0.5f + 3.5f), (H + 7.0f) * 0.5f), FVector(2.0f, 7.0f, H + 7.0f), FRotator::ZeroRotator, VhYellow);
			for (int32 i = 0; i < 6; ++i)
			{
				P(R, S::Box, FVector(Face + Out * 1.05f, Side * (W * 0.5f + 3.5f), 10.0f + i * 20.0f), FVector(0.3f, 9.0f, 3.0f), FRotator(0, 0, Side * 45.0f), VhDark);
			}
		}
	}

	// Actuator over the room-side bezel: housing, a chrome piston along the opening, hose and end cap.
	P(R, S::Box, FVector(XOut - 4.5f, 0, H + 15.0f), FVector(7.0f, W * 0.85f, 10.0f), FRotator::ZeroRotator, VhSteel);
	P(R, S::Cylinder, FVector(XOut - 8.4f, -W * 0.12f, H + 15.0f), FVector(2.6f, 2.6f, W * 0.55f), VhAlongY, VhChrome);
	P(R, S::Box, FVector(XOut - 8.6f, W * 0.2f, H + 15.0f), FVector(1.2f, 6.0f, 6.0f), FRotator::ZeroRotator, VhDark);
	P(R, S::Cylinder, FVector(XOut - 6.0f, W * 0.43f + 3.0f, H + 8.0f), FVector(1.4f, 1.4f, 16.0f), FRotator::ZeroRotator, VhDark);
	P(R, S::Box, FVector(XOut - 9.2f, -W * 0.3f, H + 15.0f), FVector(0.3f, 22.0f, 4.0f), FRotator::ZeroRotator, FLinearColor(0.85f, 0.84f, 0.8f)); // stencil plate

	// The grille: framed louvres with a centre stile and pull handles on both faces. It slides sideways into the
	// wall pocket when it opens.
	Grille = AMarsPropBuilder::AddPivot(R, FVector(Xc, 0, 0), FRotator::ZeroRotator, TEXT("Grille"));
	if (Grille)
	{
		const float Gw = W - 4.0f, Gh = H - 4.0f;
		P(Grille, S::Box, FVector(0, 0, 4.0f), FVector(3.0f, Gw, 4.0f), FRotator::ZeroRotator, VhSteel);
		P(Grille, S::Box, FVector(0, 0, Gh), FVector(3.0f, Gw, 4.0f), FRotator::ZeroRotator, VhSteel);
		for (const float Side : { -1.0f, 1.0f })
		{
			P(Grille, S::Box, FVector(0, Side * (Gw * 0.5f - 2.0f), Gh * 0.5f + 2.0f), FVector(3.0f, 4.0f, Gh - 4.0f), FRotator::ZeroRotator, VhSteel);
			P(Grille, S::Box, FVector(Side * 2.4f, -Gw * 0.5f + 13.0f, Gh * 0.5f), FVector(1.4f, 2.0f, 18.0f), FRotator::ZeroRotator, VhDark);   // pull handles
		}
		for (float Z = 12.0f; Z < Gh - 6.0f; Z += 8.0f)
		{
			P(Grille, S::Box, FVector(0, 0, Z), FVector(3.4f, Gw - 6.0f, 1.1f), FRotator(-38.0f, 0, 0), AMarsPropBuilder::ScaleRGB(VhSteel, 0.85f));
		}
		P(Grille, S::Box, FVector(0.2f, 0, Gh * 0.5f + 2.0f), FVector(3.6f, 3.0f, Gh - 6.0f), FRotator::ZeroRotator, VhSteel);  // centre stile
		P(Grille, S::Box, FVector(-1.9f, Gw * 0.25f, Gh - 9.0f), FVector(0.2f, 14.0f, 3.0f), FRotator::ZeroRotator, VhYellow);  // "M-1" ID band
	}
	if (Blocker)
	{
		Blocker->SetRelativeLocation(FVector(Xc, 0, H * 0.5f));
		Blocker->SetBoxExtent(FVector(3.0f, W * 0.5f, H * 0.5f));
	}

	// Push-button panels: one on the room wall beside the opening, one on the shaft's side wall just inside.
	BuildPanel(0, FVector(XOut - 0.4f, W * 0.5f + 26.0f, 0.0f), FRotator(0.0f, 180.0f, 0.0f));
	BuildPanel(1, FVector(XIn + 32.0f, ShaftHalfWidth - 0.4f, 0.0f), FRotator(0.0f, -90.0f, 0.0f));

	// Shaft fan on the opposite wall, just inside: housing ring, guard, five-blade rotor.
	if (bFan)
	if (USceneComponent* Fan = AMarsPropBuilder::AddPivot(R, FVector(XIn + 48.0f, -ShaftHalfWidth + 0.4f, 92.0f), FRotator(0.0f, 90.0f, 0.0f), NAME_None))
	{
		P(Fan, S::Cylinder, FVector(2.5f, 0, 0), FVector(30.0f, 30.0f, 5.0f), VhAlongX, VhSteel);
		P(Fan, S::Cylinder, FVector(0.6f, 0, 0), FVector(26.0f, 26.0f, 1.2f), VhAlongX, VhDark);
		for (const float Roll : { 45.0f, -45.0f })
		{
			P(Fan, S::Box, FVector(5.4f, 0, 0), FVector(0.6f, 27.0f, 1.0f), FRotator(0, 0, Roll), VhSteel);              // guard
		}
		FanRotor = AMarsPropBuilder::AddPivot(Fan, FVector(3.4f, 0, 0), FRotator::ZeroRotator, NAME_None);
		if (FanRotor)
		{
			P(FanRotor, S::Cylinder, FVector(0, 0, 0), FVector(5.0f, 5.0f, 2.4f), VhAlongX, VhDark);
			for (int32 b = 0; b < 5; ++b)
			{
				const float A = b * 72.0f;
				const float Rad = FMath::DegreesToRadians(A);
				P(FanRotor, S::Box, FVector(0, FMath::Cos(Rad) * 7.0f, FMath::Sin(Rad) * 7.0f), FVector(0.8f, 3.4f, 10.0f), FRotator(0, 0, A - 90.0f) + FRotator(0, 18.0f, 0), AMarsPropBuilder::ScaleRGB(VhSteel, 1.1f));
			}
		}
	}
	SetLamps(VhReady, 3.0f);
}

void AMarsVentHatch::BuildPanel(int32 Index, const FVector& Location, const FRotator& Rotation)
{
	using S = EMarsPropShape;
	USceneComponent* Panel = AMarsPropBuilder::AddPivot(GetRootComponent(), Location, Rotation, NAME_None);
	if (!Panel)
	{
		return;
	}
	auto P = [Panel](S Shape, const FVector& L, const FVector& Sz, const FRotator& Rot, const FLinearColor& C, float E = 0.0f, bool bCol = false)
	{
		return AMarsPropBuilder::AddPart(Panel, Shape, L, Sz, Rot, C, E, bCol, TEXT("NoDetail"));
	};
	// Panel-local: +X out of the wall toward you, Y along the wall, Z up from the floor.
	P(S::Box, FVector(0.75f, 0, 98.0f), FVector(1.5f, 16.0f, 27.0f), FRotator::ZeroRotator, VhDark, 0.0f, true);             // backplate
	P(S::Box, FVector(2.6f, 0, 98.0f), FVector(4.0f, 12.0f, 20.0f), FRotator::ZeroRotator, VhSteel, 0.0f, true);             // housing
	P(S::Cylinder, FVector(4.9f, 0, 101.0f), FVector(8.0f, 8.0f, 1.4f), VhAlongX, VhYellow);                                  // guard ring
	if (USceneComponent* Cap = AMarsPropBuilder::AddPivot(Panel, FVector(5.4f, 0, 101.0f), FRotator::ZeroRotator, NAME_None))
	{
		ButtonCaps[Index] = Cap;
		if (UStaticMeshComponent* Mushroom = AMarsPropBuilder::AddPart(Cap, S::Cylinder, FVector(0.9f, 0, 0), FVector(5.6f, 5.6f, 2.0f), VhAlongX, VhReady, 0.8f, true, TEXT("NoDetail")))
		{
			Lamps.Add(Mushroom);
		}
	}
	if (UStaticMeshComponent* Lamp = P(S::Box, FVector(4.7f, 0, 109.5f), FVector(1.0f, 5.0f, 1.6f), FRotator::ZeroRotator, VhReady, 3.0f))
	{
		Lamps.Add(Lamp);
	}
	P(S::Box, FVector(4.75f, 0, 94.0f), FVector(0.3f, 9.0f, 2.0f), FRotator::ZeroRotator, FLinearColor(0.85f, 0.84f, 0.8f)); // label
	P(S::Box, FVector(4.85f, -1.0f, 94.2f), FVector(0.1f, 5.0f, 0.6f), FRotator::ZeroRotator, VhDark);
	P(S::Box, FVector(4.8f, 4.2f, 90.5f), FVector(1.6f, 2.0f, 8.0f), FRotator(0, 0, -20.0f), FLinearColor(0.9f, 0.32f, 0.08f)); // manual release lever
	P(S::Cylinder, FVector(1.6f, -5.0f, 43.0f), FVector(2.2f, 2.2f, 86.0f), FRotator::ZeroRotator, VhDark);                  // conduit to the floor
}

void AMarsVentHatch::SetLamps(const FLinearColor& Color, float Emissive)
{
	for (UStaticMeshComponent* L : Lamps)
	{
		if (UMaterialInstanceDynamic* MID = L ? Cast<UMaterialInstanceDynamic>(L->GetMaterial(0)) : nullptr)
		{
			MID->SetVectorParameterValue(TEXT("BaseColor"), Color);
			MID->SetVectorParameterValue(TEXT("EmissiveColor"), Color * Emissive);
		}
	}
}

bool AMarsVentHatch::IsPlayerInDoorway(const AMarsCharacter* C) const
{
	if (!C)
	{
		return false;
	}
	const FVector L = GetActorTransform().InverseTransformPosition(C->GetActorLocation());
	// Only where a closing grille (and its blocker) would actually meet the capsule.
	const float GrilleX = (InnerDepth - OuterDepth) * 0.5f;
	return FMath::Abs(L.X - GrilleX) < 46.0f && FMath::Abs(L.Y) < Opening.X * 0.5f + 20.0f;
}

float AMarsVentHatch::FixSeconds(const AMarsCharacter* C) const
{
	const UMarsInventoryComponent* Inv = C ? C->GetInventory() : nullptr;
	const bool bWrench = Inv && Inv->HasItem(EMarsItemType::TorqueWrench);
	const bool bWelder = Inv && Inv->HasItem(EMarsItemType::WeldSealantGun);
	switch (Fault)
	{
	case EMarsVentFault::Jammed:  return bWrench ? 2.0f : 4.5f;
	case EMarsVentFault::Airflow: return 3.0f;
	case EMarsVentFault::Damaged: return (bWrench || bWelder) ? 2.5f : 5.5f;
	default:                      return 1.0f;
	}
}

void AMarsVentHatch::SetFault(EMarsVentFault NewFault)
{
	if (Fault == NewFault)
	{
		return;
	}
	Fault = NewFault;
	FixProgress = 0.0f;
	AMarsCharacter* C = Player();
	UMarsAudioManager* Audio = C ? C->GetAudioManager() : nullptr;
	switch (Fault)
	{
	case EMarsVentFault::Jammed:
		StuckAt = FMath::Clamp(Open01, 0.25f, 0.45f);
		if (Audio)
		{
			Audio->PlayCherenkovZap(0.5f);
			Audio->PlayHydraulicSqueak(1.0f);
		}
		break;
	case EMarsVentFault::Airflow:
		bWantOpen = true;   // ventilation interlock: the hatch holds itself open while the fan is down
		if (Audio)
		{
			Audio->PlayHullGroan(GetActorLocation(), 0.4f);
		}
		break;
	case EMarsVentFault::Damaged:
		StuckAt = Open01;
		if (Grille)
		{
			Grille->SetRelativeRotation(FRotator(0.0f, 4.0f, 7.0f));   // bent in its track
		}
		break;
	default:
		if (Grille)
		{
			Grille->SetRelativeRotation(FRotator::ZeroRotator);
		}
		break;
	}
	if (Fault != EMarsVentFault::None)
	{
		bFaultHintPending = true;
		if (C && FVector::Dist(C->GetActorLocation(), GetActorLocation()) < 1500.0f)
		{
			static const TCHAR* const Headline[] = { TEXT(""), TEXT("ACTUATOR JAMMED"), TEXT("AIRFLOW FAULT - SHAFT FAN STALLED"), TEXT("GRILLE DAMAGED") };
			C->ShowNotification(FText::FromString(FString::Printf(TEXT("VENT HATCH %s: %s"), *Label, Headline[static_cast<int32>(Fault)])), 3.5f);
		}
	}
}

float AMarsVentHatch::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	const float Taken = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	if (DamageAmount > 0.0f && Fault != EMarsVentFault::Damaged)
	{
		SetFault(EMarsVentFault::Damaged);
		AMarsImpactFX::Spawn(GetWorld(), GetActorLocation() + FVector(0, 0, Opening.Y * 0.5f), GetActorForwardVector(), EMarsImpactType::Metal);
	}
	return Taken;
}

void AMarsVentHatch::Toggle(AMarsCharacter* C)
{
	if (bWantOpen && IsPlayerInDoorway(C))
	{
		C->ShowNotification(FText::FromString(TEXT("VENT HATCH: STAND CLEAR OF THE OPENING")), 2.0f);
		return;
	}
	bWantOpen = !bWantOpen;
	++Uses;
	if (UMarsAudioManager* Audio = C ? C->GetAudioManager() : nullptr)
	{
		Audio->PlayHydraulicSqueak(0.55f);
		Audio->PlayDoorSlide(GetActorLocation());
	}
	// The first breakdown is scripted (third use) so everyone meets it once; after that it is rare.
	if (Uses == 3 || (Uses > 3 && FMath::FRand() < 0.07f))
	{
		Open01 = FMath::Max(Open01, 0.3f);
		SetFault(EMarsVentFault::Jammed);
	}
}

void AMarsVentHatch::Interact_Implementation(AMarsCharacter* C)
{
	if (!C)
	{
		return;
	}
	// Press whichever button is on your side.
	const float Side = FVector::DotProduct(C->GetActorLocation() - GetActorLocation(), GetActorForwardVector());
	ButtonPress[Side > 0.0f ? 1 : 0] = 0.25f;
	if (UMarsAudioManager* Audio = C->GetAudioManager())
	{
		Audio->PlayRatchet();
	}
	FixProgress = 0.0f;
	if (Fault != EMarsVentFault::None)
	{
		static const TCHAR* const How[] =
		{
			TEXT(""),
			TEXT("HATCH JAMMED - HOLD E ON THE PANEL TO WORK THE MANUAL RELEASE"),
			TEXT("AIRFLOW FAULT - HOLD E TO RESET THE FAN BREAKER (THE HATCH STAYS OPEN UNTIL THEN)"),
			TEXT("GRILLE BENT - HOLD E TO WORK IT FREE"),
		};
		C->ShowNotification(FText::FromString(How[static_cast<int32>(Fault)]), 3.0f);
		return;
	}
	Toggle(C);
}

void AMarsVentHatch::InteractHold_Implementation(AMarsCharacter* C, float DeltaSeconds)
{
	if (!C || Fault == EMarsVentFault::None)
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now - LastHold > 0.25)
	{
		FixProgress = 0.0f;
	}
	LastHold = Now;
	FixProgress += DeltaSeconds;
	if (FMath::Fmod(FixProgress, 0.45f) < DeltaSeconds && C->GetAudioManager())
	{
		C->GetAudioManager()->PlayRatchet();
	}
	if (FixProgress >= FixSeconds(C))
	{
		const EMarsVentFault Was = Fault;
		SetFault(EMarsVentFault::None);
		if (Was == EMarsVentFault::Jammed)
		{
			bWantOpen = true;   // the manual release lets the grille run all the way open
		}
		if (Was == EMarsVentFault::Airflow)
		{
			FanSpeed = 0.05f;   // spins back up
		}
		static const TCHAR* const Done[] = { TEXT(""), TEXT("MANUAL RELEASE WORKED - HATCH FREE"), TEXT("FAN BREAKER RESET - AIRFLOW RESTORED"), TEXT("GRILLE STRAIGHTENED - HATCH WORKING") };
		C->ShowNotification(FText::FromString(Done[static_cast<int32>(Was)]), 3.0f);
		if (UMarsAudioManager* Audio = C->GetAudioManager())
		{
			Audio->PlayUIBeep(1.5f);
		}
	}
}

FText AMarsVentHatch::GetInteractionPrompt_Implementation(AMarsCharacter* C) const
{
	const float Pct = FMath::Clamp(FixProgress / FMath::Max(FixSeconds(C), 0.1f), 0.0f, 1.0f) * 100.0f;
	switch (Fault)
	{
	case EMarsVentFault::Jammed:
		return FText::FromString(FString::Printf(TEXT("VENT HATCH %s: JAMMED   [Hold E] Manual release  %.0f%%"), *Label, Pct));
	case EMarsVentFault::Airflow:
		return FText::FromString(FString::Printf(TEXT("VENT HATCH %s: AIRFLOW FAULT   [Hold E] Reset fan breaker  %.0f%%"), *Label, Pct));
	case EMarsVentFault::Damaged:
		return FText::FromString(FString::Printf(TEXT("VENT HATCH %s: GRILLE BENT   [Hold E] Work it free  %.0f%%"), *Label, Pct));
	default:
		return FText::FromString(FString::Printf(TEXT("[E] Vent hatch %s: %s"), *Label, bWantOpen ? TEXT("close") : TEXT("open")));
	}
}

void AMarsVentHatch::OnPlayerEnteredShaft(AMarsCharacter* C)
{
	++Entries;
	MarsHints::Trigger(this, TEXT("VentEnter"));
	// The second trip through, the fan gives out (and now and then afterwards).
	if (Fault == EMarsVentFault::None && (Entries == 2 || (Entries > 2 && FMath::FRand() < 0.1f)))
	{
		SetFault(EMarsVentFault::Airflow);
	}
	// Something in the shaft: scripted the first time after Sol 1 (or once the infection has a hold), then rare.
	const UPlayerBiometricsComponent* Bio = C->GetBiometrics();
	const UMarsEnvironmentSubsystem* Env = GetWorld()->GetSubsystem<UMarsEnvironmentSubsystem>();
	const bool bReady = (Env && Env->GetSolNumber() >= 2) || (Bio && Bio->GetStageIndex() >= 2);
	const float Threat = Bio ? FMath::Max(Bio->GetNeglect01(), Bio->NarrativeEscalation * 0.7f) : 0.0f;
	const bool bFirst = GVentAmbushWorld.Get() != GetWorld();
	if (bAmbushes && AmbushCooldown <= 0.0f && ((bReady && bFirst) || (!bFirst && Threat > 0.3f && FMath::FRand() < 0.25f)))
	{
		StartAmbush();
	}
}

void AMarsVentHatch::StartAmbush()
{
	AMarsCharacter* C = Player();
	if (!C || Ambush.IsValid())
	{
		return;
	}
	GVentAmbushWorld = GetWorld();
	AmbushCooldown = 150.0f;
	// Crouched at the far end of the shaft, facing you.
	const float Ahead = FMath::Clamp(ShaftLength * 0.7f, 250.0f, 900.0f);
	const FVector At = GetActorTransform().TransformPosition(FVector(InnerDepth + Ahead, 0.0f, 2.0f));
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AHallucinationPhantom* Thing = GetWorld()->SpawnActor<AHallucinationPhantom>(AHallucinationPhantom::StaticClass(), At, FRotator(0.0f, GetActorRotation().Yaw + 180.0f, 0.0f), Params);
	if (!Thing)
	{
		return;
	}
	Thing->InitVentAmbush(C, 0.75f);
	Ambush = Thing;
	AmbushEndTimer = -1.0f;
	if (Shaft)
	{
		Shaft->ForceFlicker(6.0f);
	}
	if (UMarsAudioManager* Audio = C->GetAudioManager())
	{
		Audio->PlayDreadDrone();
		Audio->PlayPhantom(EPhantomType::MetalScraping, At, 1.0f);
		Audio->PlayWetClicks(At);
	}
	C->AddCameraShake(0.4f);
	C->ShowNotification(FText::FromString(TEXT("[something is crouched in the shaft ahead of you]")), 3.0f);
	UE_LOG(LogMarsSurvival, Log, TEXT("Vent ambush in %s"), *Label);
}

void AMarsVentHatch::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	AMarsCharacter* C = Player();
	const float Dist = C ? FVector::Dist(C->GetActorLocation(), GetActorLocation()) : 1e9f;
	AmbushCooldown = FMath::Max(AmbushCooldown - DeltaTime, 0.0f);

	// Motion: faults hold the grille where it is (an airflow fault forces it open).
	float Target = bWantOpen ? 1.0f : 0.0f;
	if (Fault == EMarsVentFault::Jammed || Fault == EMarsVentFault::Damaged)
	{
		Target = StuckAt;
	}
	// Safety sensor: a closing grille bounces back if you step into the opening.
	if (!bWantOpen && Open01 > 0.02f && Fault == EMarsVentFault::None && IsPlayerInDoorway(C))
	{
		bWantOpen = true;
		Target = 1.0f;
		C->ShowNotification(FText::FromString(TEXT("VENT HATCH: SAFETY SENSOR - REOPENING")), 1.5f);
	}
	const float Before = Open01;
	Open01 = FMath::FInterpConstantTo(Open01, Target, DeltaTime, 1.1f);
	const bool bMoving = !FMath::IsNearlyEqual(Before, Open01, 1e-4f);
	if (bWasMoving && !bMoving && C && C->GetAudioManager() && Dist < 2000.0f)
	{
		C->GetAudioManager()->PlayRatchet();   // seats in its track
	}
	bWasMoving = bMoving;
	if (Grille)
	{
		const FVector Base = Grille->GetRelativeLocation();
		Grille->SetRelativeLocation(FVector(Base.X, Opening.X * FMath::SmoothStep(0.0f, 1.0f, Open01), Base.Z));
	}
	if (Blocker)
	{
		Blocker->SetCollisionEnabled(Open01 < 0.85f ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	}

	// Buttons spring back after a press.
	for (int32 i = 0; i < 2; ++i)
	{
		ButtonPress[i] = FMath::Max(ButtonPress[i] - DeltaTime, 0.0f);
		if (ButtonCaps.IsValidIndex(i) && ButtonCaps[i])
		{
			ButtonCaps[i]->SetRelativeLocation(FVector(5.4f - (ButtonPress[i] > 0.0f ? 1.3f : 0.0f), 0.0f, 101.0f));
		}
	}

	// Fan: stalls on an airflow fault, spins back up after a reset.
	FanSpeed = FMath::FInterpTo(FanSpeed, Fault == EMarsVentFault::Airflow ? 0.0f : 1.0f, DeltaTime, Fault == EMarsVentFault::Airflow ? 0.6f : 1.2f);
	FanAngle = FMath::Fmod(FanAngle + DeltaTime * 840.0f * FanSpeed, 360.0f);
	if (FanRotor)
	{
		FanRotor->SetRelativeRotation(FRotator(0.0f, 0.0f, FanAngle));
	}

	// Status lamps: green closed, amber open, red strobe on a fault (amber strobe for airflow).
	const bool bBlink = FMath::Frac(GetWorld()->GetTimeSeconds() * 2.0f) < 0.5f;
	switch (Fault)
	{
	case EMarsVentFault::None:    SetLamps(Open01 > 0.5f ? VhOpen : VhReady, 3.0f); break;
	case EMarsVentFault::Airflow: SetLamps(VhOpen, bBlink ? 7.0f : 0.6f); break;
	default:                      SetLamps(VhFault, bBlink ? 8.0f : 0.8f); break;
	}

	// Jammed actuator: sparks from the motor housing.
	if (Fault == EMarsVentFault::Jammed && Dist < 2500.0f)
	{
		SparkTimer -= DeltaTime;
		if (SparkTimer <= 0.0f)
		{
			SparkTimer = FMath::FRandRange(0.5f, 1.5f);
			AMarsImpactFX::Spawn(GetWorld(), GetActorTransform().TransformPosition(FVector(-OuterDepth - 8.0f, Opening.X * 0.2f, Opening.Y + 15.0f)), -GetActorForwardVector(), EMarsImpactType::Metal);
		}
	}

	// A.R.I.A. talks you through a breakdown the first time you are near one.
	if (bFaultHintPending && Fault != EMarsVentFault::None && Dist < 900.0f)
	{
		bFaultHintPending = false;
		static const TCHAR* const HintTag[] = { TEXT(""), TEXT("VentJammed"), TEXT("VentAirflow"), TEXT("VentDamaged") };
		MarsHints::Trigger(this, HintTag[static_cast<int32>(Fault)]);
	}

	// Entering the shaft (the hatch you came through handles it).
	const bool bInShaft = C && Shaft && C->GetCurrentModule() == Shaft;
	if (bInShaft && !bPlayerInShaft && Dist < 450.0f)
	{
		OnPlayerEnteredShaft(C);
	}
	bPlayerInShaft = bInShaft;

	// After an ambush: once it has struck or come apart, A.R.I.A. says her piece (once).
	if (Ambush.IsValid() && Ambush->IsDissolving() && AmbushEndTimer < 0.0f)
	{
		AmbushEndTimer = 3.0f;
	}
	else if (!Ambush.IsValid() && AmbushEndTimer < 0.0f && AmbushCooldown > 0.0f && AmbushCooldown < 149.0f)
	{
		AmbushEndTimer = 3.0f;
	}
	if (AmbushEndTimer > 0.0f)
	{
		AmbushEndTimer -= DeltaTime;
		if (AmbushEndTimer <= 0.0f)
		{
			AmbushEndTimer = 0.0f;
			MarsHints::Trigger(this, TEXT("VentAmbush"));
		}
	}
}
