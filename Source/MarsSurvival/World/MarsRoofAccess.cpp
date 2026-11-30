#include "World/MarsRoofAccess.h"

#include "MarsSurvival.h"
#include "AI/AriaSubsystem.h"
#include "Audio/MarsAudioManager.h"
#include "Core/MarsHints.h"
#include "Equipment/MarsImpactFX.h"
#include "Player/EVASuitComponent.h"
#include "Player/MarsCharacter.h"
#include "Props/MarsPropBuilder.h"
#include "World/MarsEnvironmentSubsystem.h"
#include "World/MarsSolarStormManager.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	const FLinearColor RaSteel(0.42f, 0.43f, 0.45f);
	const FLinearColor RaDark(0.08f, 0.085f, 0.09f);
	const FLinearColor RaWhite(0.82f, 0.82f, 0.8f);
	const FLinearColor RaYellow(0.88f, 0.68f, 0.12f);
	const FRotator RaAlongX(90.0f, 0.0f, 0.0f);
	const FRotator RaAlongY(0.0f, 0.0f, 90.0f);

	UStaticMeshComponent* RaPart(USceneComponent* Parent, EMarsPropShape Shape, const FVector& L, const FVector& Sz, const FRotator& R, const FLinearColor& C, float E = 0.0f, bool bCol = false)
	{
		return AMarsPropBuilder::AddPart(Parent, Shape, L, Sz, R, C, E, bCol, TEXT("NoDetail"));
	}
}

// ============================================================================
// Roof sensor
// ============================================================================

AMarsRoofSensor::AMarsRoofSensor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.2f;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

FString AMarsRoofSensor::RoleName(EMarsRoofSensorRole InRole)
{
	switch (InRole)
	{
	case EMarsRoofSensorRole::RelayPanel:   return TEXT("RELAY PANEL");
	case EMarsRoofSensorRole::SolarTracker: return TEXT("SOLAR TRACKER");
	default:                                return TEXT("WEATHER MAST");
	}
}

bool AMarsRoofSensor::IsWorking(const UObject* WorldContext, EMarsRoofSensorRole InRole)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World)
	{
		return true;
	}
	for (TActorIterator<AMarsRoofSensor> It(World); It; ++It)
	{
		if (It->SensorRole == InRole && It->IsDamaged())
		{
			return false;
		}
	}
	return true;
}

void AMarsRoofSensor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	using S = EMarsPropShape;
	USceneComponent* R = GetRootComponent();
	// Common: a ballast plinth on the roof, a junction box, a cable to the roof deck.
	RaPart(R, S::Box, FVector(0, 0, 4), FVector(60, 60, 8), FRotator::ZeroRotator, RaDark, 0.0f, true);
	RaPart(R, S::Box, FVector(-22, 0, 30), FVector(14, 26, 34), FRotator::ZeroRotator, RaWhite, 0.0f, true);
	RaPart(R, S::Box, FVector(-14.6f, 0, 36), FVector(0.4f, 16, 6), FRotator::ZeroRotator, RaYellow);
	Lamp = RaPart(R, S::Box, FVector(-14.6f, 0, 44), FVector(0.6f, 4, 3), FRotator::ZeroRotator, FLinearColor(0.2f, 1.0f, 0.35f), 3.0f);
	Hurt = AMarsPropBuilder::AddPivot(R, FVector(6, 0, 8), FRotator::ZeroRotator, NAME_None);
	switch (SensorRole)
	{
	case EMarsRoofSensorRole::WeatherMast:
		RaPart(Hurt, S::Cylinder, FVector(0, 0, 80), FVector(6, 6, 160), FRotator::ZeroRotator, RaSteel, 0.0f, true);
		RaPart(Hurt, S::Box, FVector(0, 0, 166), FVector(16, 16, 18), FRotator::ZeroRotator, RaWhite);
		for (int32 c = 0; c < 3; ++c)
		{
			const float A = FMath::DegreesToRadians(c * 120.0f);
			RaPart(Hurt, S::Box, FVector(FMath::Cos(A) * 9.0f, FMath::Sin(A) * 9.0f, 184), FVector(18, 1.4f, 1.4f), FRotator(0, c * 120.0f, 0), RaSteel);
			RaPart(Hurt, S::Sphere, FVector(FMath::Cos(A) * 18.0f, FMath::Sin(A) * 18.0f, 184), FVector(6, 6, 5), FRotator::ZeroRotator, RaWhite);
		}
		RaPart(Hurt, S::Box, FVector(-10, 0, 194), FVector(22, 2, 9), FRotator::ZeroRotator, RaSteel);       // vane
		RaPart(Hurt, S::Cylinder, FVector(10, 0, 140), FVector(10, 10, 14), FRotator::ZeroRotator, RaWhite);   // radiation shield
		break;
	case EMarsRoofSensorRole::RelayPanel:
		RaPart(Hurt, S::Box, FVector(0, 0, 60), FVector(40, 56, 104), FRotator::ZeroRotator, RaWhite, 0.0f, true);
		RaPart(Hurt, S::Box, FVector(20.6f, 0, 60), FVector(1.2f, 50, 96), FRotator::ZeroRotator, AMarsPropBuilder::ScaleRGB(RaWhite, 0.92f));   // door
		RaPart(Hurt, S::Box, FVector(21.8f, 20, 60), FVector(1.6f, 2.0f, 14), FRotator::ZeroRotator, RaSteel);
		for (int32 v = 0; v < 5; ++v)
		{
			RaPart(Hurt, S::Box, FVector(21.4f, -12, 30.0f + v * 4.0f), FVector(0.4f, 20, 1.4f), FRotator::ZeroRotator, RaDark);
		}
		RaPart(Hurt, S::Cylinder, FVector(0, -14, 152), FVector(2, 2, 80), FRotator::ZeroRotator, RaDark);     // whip antennas
		RaPart(Hurt, S::Cylinder, FVector(0, 14, 142), FVector(2, 2, 60), FRotator::ZeroRotator, RaDark);
		RaPart(Hurt, S::Cylinder, FVector(0, 0, 118), FVector(40, 40, 4), FRotator(-35, 0, 0), RaWhite);      // patch dish
		break;
	case EMarsRoofSensorRole::SolarTracker:
		RaPart(Hurt, S::Cylinder, FVector(0, 0, 50), FVector(10, 10, 100), FRotator::ZeroRotator, RaSteel, 0.0f, true);
		RaPart(Hurt, S::Box, FVector(0, 0, 104), FVector(14, 20, 10), FRotator::ZeroRotator, RaDark);         // drive
		RaPart(Hurt, S::Box, FVector(0, 0, 118), FVector(130, 90, 4), FRotator(-30, 0, 0), FLinearColor(0.06f, 0.09f, 0.18f));
		for (int32 g = -2; g <= 2; ++g)
		{
			RaPart(Hurt, S::Box, FVector(g * 26.0f * 0.87f, 0, 118.0f + g * 26.0f * 0.5f + 2.2f), FVector(1, 90, 0.5f), FRotator(-30, 0, 0), RaSteel);
		}
		RaPart(Hurt, S::Box, FVector(0, 0, 118), FVector(134, 94, 2), FRotator(-30, 0, 0), RaSteel);         // frame
		break;
	}
}

void AMarsRoofSensor::SetLamp(const FLinearColor& Color, float Emissive)
{
	if (UMaterialInstanceDynamic* MID = Lamp ? Cast<UMaterialInstanceDynamic>(Lamp->GetMaterial(0)) : nullptr)
	{
		MID->SetVectorParameterValue(TEXT("BaseColor"), Color);
		MID->SetVectorParameterValue(TEXT("EmissiveColor"), Color * Emissive);
	}
}

void AMarsRoofSensor::SetDamaged(bool bNewDamaged)
{
	if (bDamaged == bNewDamaged)
	{
		return;
	}
	bDamaged = bNewDamaged;
	RepairProgress = 0.0f;
	if (Hurt)
	{
		Hurt->SetRelativeRotation(bDamaged ? FRotator(-14.0f, 20.0f, 9.0f) : FRotator::ZeroRotator);
	}
	SetLamp(bDamaged ? FLinearColor(1.0f, 0.08f, 0.05f) : FLinearColor(0.2f, 1.0f, 0.35f), bDamaged ? 6.0f : 3.0f);
	if (bDamaged)
	{
		if (UAriaSubsystem* Aria = GetWorld()->GetSubsystem<UAriaSubsystem>())
		{
			Aria->SayScripted(FString::Printf(TEXT("The storm just took out the %s on the roof. It can wait until it's safe. But somebody's going to have to go up there."), *RoleName(SensorRole).ToLower()));
		}
		MarsHints::Trigger(this, TEXT("RoofDamage"));
	}
}

void AMarsRoofSensor::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (bDamaged)
	{
		SparkTimer -= DeltaTime;
		const APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
		if (SparkTimer <= 0.0f && Pawn && FVector::Dist(Pawn->GetActorLocation(), GetActorLocation()) < 3000.0f)
		{
			SparkTimer = FMath::FRandRange(0.6f, 1.8f);
			AMarsImpactFX::Spawn(GetWorld(), GetActorLocation() + FVector(0, 0, 60), FVector::UpVector, EMarsImpactType::Metal);
		}
		const bool bBlink = FMath::Frac(GetWorld()->GetTimeSeconds() * 1.5f) < 0.5f;
		SetLamp(FLinearColor(1.0f, 0.08f, 0.05f), bBlink ? 7.0f : 0.5f);
		return;
	}
	// Storm damage: checked about every 40 s while a strong dust storm or a solar storm is on, from Sol 2.
	StormCheck -= DeltaTime;
	if (StormCheck > 0.0f)
	{
		return;
	}
	StormCheck = FMath::FRandRange(35.0f, 55.0f);
	const UMarsEnvironmentSubsystem* Env = GetWorld()->GetSubsystem<UMarsEnvironmentSubsystem>();
	const UMarsSolarStormManager* Storm = UMarsSolarStormManager::Get(this);
	if (!Env || Env->GetSolNumber() < 2)
	{
		return;
	}
	const float Chance = (Env->GetStormIntensity() > 0.6f ? 0.18f : 0.0f) + (Storm && Storm->IsActive() ? 0.25f : 0.0f);
	if (FMath::FRand() < Chance)
	{
		SetDamaged(true);
	}
}

void AMarsRoofSensor::Interact_Implementation(AMarsCharacter* C)
{
	RepairProgress = 0.0f;
	if (C && !bDamaged)
	{
		C->ShowNotification(FText::FromString(FString::Printf(TEXT("%s: NOMINAL"), *RoleName(SensorRole))), 2.0f);
	}
}

void AMarsRoofSensor::InteractHold_Implementation(AMarsCharacter* C, float DeltaSeconds)
{
	if (!C || !bDamaged)
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now - LastHold > 0.25)
	{
		RepairProgress = 0.0f;
	}
	LastHold = Now;
	RepairProgress += DeltaSeconds;
	if (FMath::Fmod(RepairProgress, 0.5f) < DeltaSeconds && C->GetAudioManager())
	{
		C->GetAudioManager()->PlayRatchet();
	}
	if (RepairProgress >= 4.0f)
	{
		SetDamaged(false);
		C->ShowNotification(FText::FromString(FString::Printf(TEXT("%s REPAIRED"), *RoleName(SensorRole))), 3.0f);
		if (UAriaSubsystem* Aria = GetWorld()->GetSubsystem<UAriaSubsystem>())
		{
			static const TCHAR* const Thanks[] =
			{
				TEXT("Weather mast's back. I can see the sky again. Thank you, now get inside."),
				TEXT("Relay's up. I can hear Earth again. You have no idea how loud the silence was."),
				TEXT("Tracker's following the sun again. That's a few more watts for the heaters tonight."),
			};
			Aria->SayScripted(Thanks[static_cast<int32>(SensorRole)]);
		}
	}
}

FText AMarsRoofSensor::GetInteractionPrompt_Implementation(AMarsCharacter* C) const
{
	if (bDamaged)
	{
		return FText::FromString(FString::Printf(TEXT("%s: DAMAGED   [Hold E] Repair  %.0f%%"), *RoleName(SensorRole), RepairProgress / 4.0f * 100.0f));
	}
	return FText::FromString(FString::Printf(TEXT("%s: nominal"), *RoleName(SensorRole)));
}

// ============================================================================
// Roof hatch
// ============================================================================

AMarsRoofHatch::AMarsRoofHatch() : Super()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	UseVolume = CreateDefaultSubobject<UBoxComponent>(TEXT("UseVolume"));
	UseVolume->SetupAttachment(GetRootComponent());
	UseVolume->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	UseVolume->SetCollisionResponseToAllChannels(ECR_Ignore);
	UseVolume->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	UseVolume->SetCanEverAffectNavigation(false);
}

FVector AMarsRoofHatch::GetExitPoint() const
{
	return GetActorTransform().TransformPosition(FVector(bExterior ? 130.0f : 95.0f, 0.0f, 100.0f));
}

void AMarsRoofHatch::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	using S = EMarsPropShape;
	USceneComponent* R = GetRootComponent();
	if (!bExterior)
	{
		// Ceiling hatch: a trunk through the ceiling, hatch ring and door, hand-wheel, a fixed ladder to the floor.
		UseVolume->SetRelativeLocation(FVector(-20.0f, 0.0f, CeilingHeight * 0.5f));
		UseVolume->SetBoxExtent(FVector(30.0f, 42.0f, CeilingHeight * 0.5f));
		const float H = CeilingHeight;
		RaPart(R, S::Box, FVector(0, 0, H - 4), FVector(96, 96, 8), FRotator::ZeroRotator, RaSteel);
		RaPart(R, S::Box, FVector(0, 0, H - 9), FVector(84, 84, 3), FRotator::ZeroRotator, RaYellow);
		RaPart(R, S::Cylinder, FVector(0, 0, H - 12), FVector(70, 70, 4), FRotator::ZeroRotator, RaWhite);    // hatch door
		RaPart(R, S::Cylinder, FVector(0, 0, H - 16), FVector(30, 30, 3), FRotator::ZeroRotator, RaDark);     // hand-wheel
		RaPart(R, S::Box, FVector(0, 0, H - 16), FVector(30, 3, 3), FRotator::ZeroRotator, RaDark);
		RaPart(R, S::Box, FVector(0, 0, H - 16), FVector(3, 30, 3), FRotator::ZeroRotator, RaDark);
		for (const float Side : { -1.0f, 1.0f })
		{
			RaPart(R, S::Box, FVector(-38, Side * 22.0f, H * 0.5f), FVector(5, 4, H), FRotator::ZeroRotator, RaYellow, 0.0f, true);
		}
		for (float Z = 30.0f; Z < H - 30.0f; Z += 30.0f)
		{
			RaPart(R, S::Cylinder, FVector(-38, 0, Z), FVector(3, 3, 42), RaAlongY, RaSteel);
		}
		RaPart(R, S::Box, FVector(-30, 46, H - 50), FVector(4, 16, 22), FRotator::ZeroRotator, RaDark, 0.0f, true);   // lock panel
		RaPart(R, S::Box, FVector(-27.8f, 46, H - 46), FVector(0.4f, 10, 4), FRotator::ZeroRotator, FLinearColor(1.0f, 0.62f, 0.12f), 2.0f);
		RaPart(R, S::Box, FVector(-27.8f, 46, H - 54), FVector(0.4f, 12, 2.5f), FRotator::ZeroRotator, RaWhite);
	}
	else
	{
		// Roof coaming: raised curb, a lid propped open on its hinge, hand-wheel, grab rails, hazard band.
		UseVolume->SetRelativeLocation(FVector(0.0f, 0.0f, 45.0f));
		UseVolume->SetBoxExtent(FVector(50.0f, 50.0f, 45.0f));
		for (const float Side : { -1.0f, 1.0f })
		{
			RaPart(R, S::Box, FVector(Side * 46.0f, 0, 16), FVector(8, 100, 32), FRotator::ZeroRotator, RaWhite, 0.0f, true);
			RaPart(R, S::Box, FVector(0, Side * 46.0f, 16), FVector(84, 8, 32), FRotator::ZeroRotator, RaWhite, 0.0f, true);
			RaPart(R, S::Box, FVector(0, Side * 50.5f, 26), FVector(84, 0.6f, 6), FRotator::ZeroRotator, RaYellow);
			RaPart(R, S::Cylinder, FVector(Side * 60.0f, 0, 60), FVector(3.6f, 3.6f, 60), FRotator::ZeroRotator, RaYellow, 0.0f, true);   // grab rails
			RaPart(R, S::Cylinder, FVector(Side * 60.0f, 0, 90), FVector(3.6f, 3.6f, 40), RaAlongY, RaYellow);
		}
		RaPart(R, S::Box, FVector(0, 0, 4), FVector(84, 84, 4), FRotator::ZeroRotator, RaDark);                // dark well
		if (USceneComponent* Lid = AMarsPropBuilder::AddPivot(R, FVector(-46, 0, 33), FRotator(70.0f, 0.0f, 0.0f), NAME_None))
		{
			RaPart(Lid, S::Cylinder, FVector(46, 0, 2), FVector(90, 90, 5), FRotator::ZeroRotator, RaWhite);
			RaPart(Lid, S::Cylinder, FVector(46, 0, 6), FVector(30, 30, 3), FRotator::ZeroRotator, RaDark);
		}
		RaPart(R, S::Box, FVector(70, 0, 2), FVector(30, 70, 4), FRotator::ZeroRotator, RaYellow);             // step plate
	}
}

void AMarsRoofHatch::Interact_Implementation(AMarsCharacter* C)
{
	if (!C || Cycling.IsValid() || !Partner)
	{
		return;
	}
	if (!bExterior)
	{
		const UEVASuitComponent* Suit = C->GetSuit();
		if (!Suit || !Suit->IsSuitDonned())
		{
			C->ShowNotification(FText::FromString(TEXT("ROOF HATCH LOCKED: VACUUM BEYOND. PUT YOUR SUIT ON FIRST (EVA PREP)")), 3.5f);
			if (!MarsHints::Trigger(this, TEXT("RoofLocked")))
			{
				if (UAriaSubsystem* Aria = GetWorld()->GetSubsystem<UAriaSubsystem>())
				{
					Aria->SayScripted(TEXT("Not without your suit, sweetheart. There's nothing up there to breathe."));
				}
			}
			return;
		}
	}
	Cycling = C;
	CycleTime = 0.0f;
	if (UMarsAudioManager* Audio = C->GetAudioManager())
	{
		Audio->PlayAirlockHiss(GetActorLocation(), 2.0f);
		Audio->PlayRatchet();
	}
	C->ShowNotification(FText::FromString(bExterior ? TEXT("CYCLING THE ROOF HATCH - GOING IN") : TEXT("CYCLING THE ROOF HATCH - GOING UP")), 2.0f);
}

void AMarsRoofHatch::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	AMarsCharacter* C = Cycling.Get();
	if (!C)
	{
		return;
	}
	CycleTime += DeltaTime;
	if (CycleTime < 2.0f || !Partner)
	{
		return;
	}
	Cycling = nullptr;
	const FVector Exit = Partner->GetExitPoint();
	C->SetActorLocation(Exit, false, nullptr, ETeleportType::TeleportPhysics);
	if (AController* Controller = C->GetController())
	{
		Controller->SetControlRotation(FRotator(0.0f, Partner->GetActorRotation().Yaw, 0.0f));
	}
	if (APlayerController* PC = Cast<APlayerController>(C->GetController()))
	{
		if (PC->PlayerCameraManager)
		{
			PC->PlayerCameraManager->StartCameraFade(1.0f, 0.0f, 1.2f, FLinearColor::Black, false, false);
		}
	}
	if (!bExterior)
	{
		MarsHints::Trigger(this, TEXT("RoofHatch"));
		const UMarsEnvironmentSubsystem* Env = GetWorld()->GetSubsystem<UMarsEnvironmentSubsystem>();
		const UMarsSolarStormManager* Storm = UMarsSolarStormManager::Get(this);
		if ((Env && Env->GetStormIntensity() > 0.5f) || (Storm && Storm->IsThreat()))
		{
			MarsHints::Trigger(this, TEXT("RoofStorm"));
		}
	}
}

FText AMarsRoofHatch::GetInteractionPrompt_Implementation(AMarsCharacter* C) const
{
	if (Cycling.IsValid())
	{
		return FText::FromString(TEXT("Cycling..."));
	}
	if (bExterior)
	{
		return FText::FromString(TEXT("[E] Roof hatch: climb back inside"));
	}
	const UEVASuitComponent* Suit = C ? C->GetSuit() : nullptr;
	return FText::FromString(Suit && Suit->IsSuitDonned() ? TEXT("[E] Roof hatch: climb out onto the catwalk") : TEXT("Roof hatch (suit required - vacuum outside)"));
}
