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
	// Safety cage, sized like a real one (72 cm wide, 75 cm deep from the rungs) so the climber is inside it: the old
	// 34 cm hoops cut through the climber's head and swept across the camera. Each hoop: a flared bracket off each
	// rail, straight sides, a half-round back; seven vertical straps tie them together. It ends below the top landing
	// so stepping off over the top is not through the bars.
	const float CageR = 36.0f;              // half width
	const float CageX = 75.0f - CageR;      // centre of the half-round
	const float CageTop = ClimbHeight - 12.0f;
	TArray<FVector2D> Hoop;
	Hoop.Add(FVector2D(-4.0f, -24.0f));
	Hoop.Add(FVector2D(8.0f, -CageR));
	for (int32 k = 0; k <= 8; ++k)
	{
		const float A = PI * (static_cast<float>(k) / 8.0f) - HALF_PI;
		Hoop.Add(FVector2D(CageX + CageR * FMath::Cos(A), CageR * FMath::Sin(A)));
	}
	Hoop.Add(FVector2D(8.0f, CageR));
	Hoop.Add(FVector2D(-4.0f, 24.0f));
	int32 Hoops = 0;
	for (float Z = CageFrom; Z <= CageTop; Z += 60.0f, ++Hoops)
	{
		for (int32 k = 1; k < Hoop.Num(); ++k)
		{
			const FVector A(Hoop[k - 1], Z), B(Hoop[k], Z);
			const FVector Dir = B - A;
			P(S::Box, (A + B) * 0.5f, FVector(Dir.Size() + 1.5f, 2.5f, 4.0f), Dir.Rotation(), LdRail);
		}
	}
	if (Hoops > 0)
	{
		const float StrapTop = CageFrom + (Hoops - 1) * 60.0f;
		const float Len = StrapTop - CageFrom + 4.0f;
		for (const int32 k : { 1, 2, 4, 6, 8, 10, 11 })
		{
			const FVector2D& Pt = Hoop[FMath::Min(k, Hoop.Num() - 1)];
			const FVector2D In = (FVector2D(CageX, 0.0f) - Pt).GetSafeNormal() * 2.0f;   // just inside the hoops
			P(S::Box, FVector(Pt.X + In.X, Pt.Y + In.Y, CageFrom + (StrapTop - CageFrom) * 0.5f), FVector(2.0f, 3.0f, Len), FRotator::ZeroRotator, LdBracket);
		}
	}

	// Climb volume: in front of the rungs, from the floor to a little above the handholds.
	ClimbVolume->SetRelativeLocation(FVector(26.0f, 0.0f, (ClimbHeight + 130.0f) * 0.5f));
	ClimbVolume->SetBoxExtent(FVector(30.0f, 34.0f, (ClimbHeight + 130.0f) * 0.5f));
}
