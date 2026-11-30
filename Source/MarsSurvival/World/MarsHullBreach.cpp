#include "World/MarsHullBreach.h"

#include "Audio/MarsAudioManager.h"
#include "Base/MarsBaseModule.h"
#include "Player/MarsCharacter.h"
#include "Props/MarsPropBuilder.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	constexpr int32 NumMotes = 16;
}

AMarsHullBreach::AMarsHullBreach()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	Strobe = CreateDefaultSubobject<UPointLightComponent>(TEXT("Strobe"));
	Strobe->SetupAttachment(GetRootComponent());
	Strobe->SetRelativeLocation(FVector(40.0f, 0.0f, 0.0f));
	Strobe->SetIntensityUnits(ELightUnits::Lumens);
	Strobe->SetIntensity(0.0f);
	Strobe->SetAttenuationRadius(450.0f);
	Strobe->SetLightColor(FLinearColor(1.0f, 0.12f, 0.06f));
	Strobe->SetCastShadows(false);
}

AMarsHullBreach* AMarsHullBreach::SpawnAt(UWorld* World, AMarsBaseModule* InModule, const FVector& Location, const FVector& Normal)
{
	if (!World || !InModule)
	{
		return nullptr;
	}
	// One breach actor per impact neighbourhood (a burst of rounds widens the same hole).
	if (AMarsHullBreach* Existing = FindNear(World, Location, 25.0f))
	{
		return Existing;
	}
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	// Local +X points out of the wall into the cabin.
	AMarsHullBreach* Breach = World->SpawnActor<AMarsHullBreach>(AMarsHullBreach::StaticClass(), Location + Normal * 0.6f, Normal.Rotation(), P);
	if (Breach)
	{
		Breach->Module = InModule;
		Breach->Build();
		if (const AMarsCharacter* Player = Cast<AMarsCharacter>(UGameplayStatics::GetPlayerPawn(World, 0)))
		{
			if (UMarsAudioManager* Audio = Player->GetAudioManager())
			{
				Audio->PlayLeakBurst(Location);
				Audio->PlayBreachAlarm();
			}
		}
	}
	return Breach;
}

AMarsHullBreach* AMarsHullBreach::FindNear(UWorld* World, const FVector& Point, float Radius)
{
	AMarsHullBreach* Best = nullptr;
	float BestD = Radius;
	for (TActorIterator<AMarsHullBreach> It(World); It; ++It)
	{
		const float D = FVector::Dist(It->GetActorLocation(), Point);
		if (!It->IsSealed() && D <= BestD)
		{
			BestD = D;
			Best = *It;
		}
	}
	return Best;
}

void AMarsHullBreach::Build()
{
	using S = EMarsPropShape;
	USceneComponent* R = GetRootComponent();
	const FLinearColor Dark(0.01f, 0.01f, 0.012f);
	const FLinearColor Torn(0.62f, 0.62f, 0.64f);
	const FLinearColor Frost(0.82f, 0.9f, 1.0f, 0.55f);

	// The hole itself + scorched rim.
	OpenParts.Add(AMarsPropBuilder::AddPart(R, S::Cylinder, FVector(0, 0, 0), FVector(9, 9, 1.2f), FRotator(90, 0, 0), Dark));
	OpenParts.Add(AMarsPropBuilder::AddPart(R, S::Cylinder, FVector(-0.2f, 0, 0), FVector(18, 18, 0.6f), FRotator(90, 0, 0), FLinearColor(0.12f, 0.1f, 0.08f)));
	// Torn metal petals bent inward around the puncture.
	for (int32 i = 0; i < 7; ++i)
	{
		const float A = i * 2.0f * PI / 7.0f + FMath::FRandRange(-0.2f, 0.2f);
		const FVector Pos(1.5f, FMath::Cos(A) * 7.0f, FMath::Sin(A) * 7.0f);
		OpenParts.Add(AMarsPropBuilder::AddPart(R, S::Box, Pos, FVector(1.0f, FMath::FRandRange(3.0f, 6.0f), FMath::FRandRange(5.0f, 9.0f)),
			FRotator(FMath::Sin(A) * 35.0f, -FMath::Cos(A) * 35.0f, FMath::RadiansToDegrees(A)), Torn));
	}
	// Frost halo: the escaping air flash-freezes moisture around the hole.
	OpenParts.Add(AMarsPropBuilder::AddPart(R, S::Cylinder, FVector(0.4f, 0, 0), FVector(42, 42, 0.4f), FRotator(90, 0, 0), Frost, 0.6f));

	// Dust / condensation motes being dragged out through the hole.
	for (int32 i = 0; i < NumMotes; ++i)
	{
		UStaticMeshComponent* M = AMarsPropBuilder::AddPart(R, S::Box, FVector(60.0f, 0, 0), FVector(1.6f, 1.6f, 1.6f), FRotator::ZeroRotator,
			i % 3 == 0 ? FLinearColor(0.85f, 0.92f, 1.0f) : FLinearColor(0.55f, 0.35f, 0.2f), i % 3 == 0 ? 1.5f : 0.1f);
		Motes.Add(M);
		MotePhase.Add(FMath::FRand());
	}
	for (UStaticMeshComponent* C : OpenParts)
	{
		if (C) { C->SetCastShadow(false); }
	}
}

bool AMarsHullBreach::AddSealProgress(float Seconds, float NeededSeconds)
{
	if (bSealed)
	{
		return false;
	}
	SealProgress += Seconds;
	if (SealProgress >= NeededSeconds)
	{
		Seal();
		return true;
	}
	return false;
}

void AMarsHullBreach::Seal()
{
	if (bSealed)
	{
		return;
	}
	bSealed = true;
	if (AMarsBaseModule* M = Module.Get())
	{
		M->PatchPunctures(1);
	}
	for (UStaticMeshComponent* C : OpenParts)
	{
		if (C) { C->SetVisibility(false); }
	}
	for (UStaticMeshComponent* C : Motes)
	{
		if (C) { C->SetVisibility(false); }
	}
	Strobe->SetIntensity(0.0f);
	// Cured sealant blister + riveted doubler plate.
	using S = EMarsPropShape;
	PatchParts.Add(AMarsPropBuilder::AddPart(GetRootComponent(), S::Cylinder, FVector(0.5f, 0, 0), FVector(30, 30, 1.5f), FRotator(90, 0, 0), FLinearColor(0.75f, 0.55f, 0.15f)));
	PatchParts.Add(AMarsPropBuilder::AddPart(GetRootComponent(), S::Box, FVector(1.2f, 0, 0), FVector(1.0f, 22, 22), FRotator(0, 0, 45), FLinearColor(0.5f, 0.52f, 0.55f)));
	for (int32 i = 0; i < 4; ++i)
	{
		const float A = i * PI * 0.5f;
		PatchParts.Add(AMarsPropBuilder::AddPart(GetRootComponent(), S::Sphere, FVector(2.0f, FMath::Cos(A) * 9.0f, FMath::Sin(A) * 9.0f), FVector(2, 2, 2), FRotator::ZeroRotator, FLinearColor(0.3f, 0.3f, 0.32f)));
	}
	if (AMarsCharacter* Player = Cast<AMarsCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
	{
		Player->ShowNotification(FText::FromString(TEXT("BREACH SEALED")), 2.5f);
	}
}

void AMarsHullBreach::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (bSealed)
	{
		SetActorTickEnabled(false);
		return;
	}
	Time += DeltaTime;
	// Patched another way (sealant on the panel, hull replaced, save loaded)? Then this hole is closed too.
	const AMarsBaseModule* M = Module.Get();
	if (!M || M->PunctureCount <= 0)
	{
		Seal();
		return;
	}
	const float Pressure01 = FMath::Clamp(M->CurrentPressureKpa / 101.3f, 0.0f, 1.0f);

	// Motes stream into the hole along a tightening spiral, faster while there is still air to lose.
	for (int32 i = 0; i < Motes.Num(); ++i)
	{
		if (!Motes[i])
		{
			continue;
		}
		const float Speed = 0.9f + 1.4f * Pressure01;
		float& Ph = MotePhase[i];
		Ph = FMath::Frac(Ph + DeltaTime * Speed);
		const float Dist = (1.0f - Ph) * 140.0f;
		const float Ang = i * 2.399f + Ph * 6.0f;
		const float Rad = 4.0f + (1.0f - Ph) * 28.0f;
		Motes[i]->SetRelativeLocation(FVector(Dist + 2.0f, FMath::Cos(Ang) * Rad, FMath::Sin(Ang) * Rad));
		Motes[i]->SetVisibility(Pressure01 > 0.05f);
	}

	// Leak strobe + whistle.
	const bool bFlash = FMath::Frac(Time * 1.6f) < 0.18f;
	Strobe->SetIntensity(bFlash ? 2600.0f : 0.0f);
	WhistleTimer -= DeltaTime;
	if (WhistleTimer <= 0.0f && Pressure01 > 0.05f)
	{
		WhistleTimer = 1.7f;
		if (AMarsCharacter* Player = Cast<AMarsCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
		{
			if (UMarsAudioManager* Audio = Player->GetAudioManager())
			{
				Audio->PlayBreachWhistle(GetActorLocation(), Pressure01);
			}
		}
	}
}
