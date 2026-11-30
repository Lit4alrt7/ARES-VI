#include "World/MarsLadder.h"

#include "Props/MarsPropBuilder.h"
#include "Components/BoxComponent.h"

namespace
{
	const FLinearColor LdRail(0.86f, 0.68f, 0.12f);
	const FLinearColor LdRung(0.42f, 0.43f, 0.45f);
	const FLinearColor LdBracket(0.2f, 0.21f, 0.22f);
}

AMarsLadder::AMarsLadder()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	ClimbVolume = CreateDefaultSubobject<UBoxComponent>(TEXT("ClimbVolume"));
	ClimbVolume->SetupAttachment(GetRootComponent());
	ClimbVolume->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
	ClimbVolume->SetGenerateOverlapEvents(true);
	ClimbVolume->SetCanEverAffectNavigation(false);
}

void AMarsLadder::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	using S = EMarsPropShape;
	USceneComponent* R = GetRootComponent();
	const float Top = ClimbHeight + 100.0f;
	auto P = [R](S Shape, const FVector& L, const FVector& Sz, const FRotator& Rot, const FLinearColor& C)
	{
		return AMarsPropBuilder::AddPart(R, Shape, L, Sz, Rot, C, 0.0f, false, TEXT("NoDetail"));
	};
	// Not "AlongY": unity builds can merge this file with ones that define AlongY at file scope (C4459).
	const FRotator RungAxis(0.0f, 0.0f, 90.0f);

	// Rails (safety yellow), rungs every 28 cm, wall brackets, feet.
	for (const float Side : { -1.0f, 1.0f })
	{
		P(S::Box, FVector(-6.0f, Side * 22.0f, Top * 0.5f), FVector(5.0f, 4.0f, Top), FRotator::ZeroRotator, LdRail);
		P(S::Box, FVector(-6.0f, Side * 22.0f, 1.0f), FVector(10.0f, 8.0f, 2.0f), FRotator::ZeroRotator, LdBracket);            // foot
		for (float Z = 60.0f; Z < Top - 20.0f; Z += 120.0f)
		{
			P(S::Box, FVector(-11.0f, Side * 22.0f, Z), FVector(10.0f, 3.0f, 4.0f), FRotator::ZeroRotator, LdBracket);           // wall bracket
		}
		// Handholds: the rails bend out over the top landing.
		P(S::Box, FVector(6.0f, Side * 22.0f, Top - 2.0f), FVector(24.0f, 4.0f, 4.0f), FRotator::ZeroRotator, LdRail);
	}
	for (float Z = 28.0f; Z < ClimbHeight + 60.0f; Z += 28.0f)
	{
		P(S::Cylinder, FVector(-6.0f, 0.0f, Z), FVector(3.0f, 3.0f, 42.0f), RungAxis, LdRung);
	}
	// Safety cage: hoops (seven segments each) and three vertical straps.
	for (float Z = CageFrom; Z < Top - 10.0f; Z += 65.0f)
	{
		FVector Prev;
		for (int32 k = 0; k <= 7; ++k)
		{
			const float A = PI * (static_cast<float>(k) / 7.0f) - HALF_PI;
			const FVector Pt(-6.0f + 34.0f * FMath::Cos(A) + 2.0f, 34.0f * FMath::Sin(A), Z);
			if (k > 0)
			{
				const FVector Dir = Pt - Prev;
				P(S::Box, (Pt + Prev) * 0.5f, FVector(Dir.Size() + 1.0f, 2.0f, 3.0f), Dir.Rotation(), LdRail);
			}
			Prev = Pt;
		}
	}
	for (const float A : { -60.0f, 0.0f, 60.0f })
	{
		const float Rad = FMath::DegreesToRadians(A);
		const float Len = Top - CageFrom;
		P(S::Box, FVector(-4.0f + 34.0f * FMath::Cos(Rad), 34.0f * FMath::Sin(Rad), CageFrom + Len * 0.5f), FVector(2.0f, 2.0f, Len), FRotator::ZeroRotator, LdRail);
	}

	// Climb volume: in front of the rungs, from the floor to a little above the handholds.
	ClimbVolume->SetRelativeLocation(FVector(26.0f, 0.0f, (ClimbHeight + 130.0f) * 0.5f));
	ClimbVolume->SetBoxExtent(FVector(30.0f, 34.0f, (ClimbHeight + 130.0f) * 0.5f));
}
