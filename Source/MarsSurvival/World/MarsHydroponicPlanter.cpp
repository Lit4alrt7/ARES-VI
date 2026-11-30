#include "World/MarsHydroponicPlanter.h"

#include "Props/MarsPropBuilder.h"
#include "Components/SceneComponent.h"

AMarsHydroponicPlanter::AMarsHydroponicPlanter()
{
	PrimaryActorTick.bCanEverTick = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
}

float AMarsHydroponicPlanter::SoilTop() const
{
	switch (Style)
	{
	// The containers are solid shapes, so the soil surface sits just above their tops (inside the rim / cap).
	case EMarsPlanterStyle::Pot:    return Size.Z - 0.2f;
	case EMarsPlanterStyle::Trough: return Size.Z + 0.8f;
	default:                        return Size.Z - 5.0f;
	}
}

float AMarsHydroponicPlanter::Spacing(EMarsFlora Flora)
{
	switch (Flora)
	{
	case EMarsFlora::Sunflower:  return 34.0f;
	case EMarsFlora::Fern:       return 40.0f;
	case EMarsFlora::Orchid:     return 36.0f;
	case EMarsFlora::Nasturtium: return 30.0f;
	case EMarsFlora::Wheat:      return 18.0f;
	case EMarsFlora::Lettuce:    return 26.0f;
	default:                     return 22.0f;
	}
}

void AMarsHydroponicPlanter::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	using S = EMarsPropShape;
	auto P = [this](S Shape, const FVector& L, const FVector& Sz, const FRotator& R, const FLinearColor& C, bool bCol = false, float E = 0.0f)
	{
		return AMarsPropBuilder::AddPart(Root, Shape, L, Sz, R, C, E, bCol, TEXT("NoDetail"));
	};
	const FLinearColor PlDark(0.06f, 0.06f, 0.065f);
	const FLinearColor PlSteel(0.45f, 0.46f, 0.48f);
	const FLinearColor PlDrip(0.15f, 0.35f, 0.7f);
	const float Top = SoilTop();

	switch (Style)
	{
	case EMarsPlanterStyle::Pot:
	{
		// Tapered glazed pot (three stacked rings, narrow at the foot), rolled rim, saucer, inner soil wall.
		const float D = Size.X;
		const float H = Size.Z;
		P(S::Cylinder, FVector(0, 0, 1.0f), FVector(D * 1.05f, D * 1.05f, 2.0f), FRotator::ZeroRotator, ContainerColor * 0.8f, true);     // saucer
		P(S::Cylinder, FVector(0, 0, 2.4f), FVector(D * 1.0f, D * 1.0f, 0.8f), FRotator::ZeroRotator, ContainerColor * 0.7f);           // saucer lip
		for (int32 r = 0; r < 3; ++r)
		{
			const float Z0 = 2.0f + (H - 4.0f) * r / 3.0f;
			const float Dr = D * (0.74f + 0.1f * r);
			P(S::Cylinder, FVector(0, 0, Z0 + (H - 4.0f) / 6.0f), FVector(Dr, Dr, (H - 4.0f) / 3.0f + 0.4f), FRotator::ZeroRotator, ContainerColor, r == 1);
		}
		P(S::Cylinder, FVector(0, 0, H - 1.75f), FVector(D * 1.04f, D * 1.04f, 2.5f), FRotator::ZeroRotator, ContainerColor * 0.95f);   // rolled rim (soil sits just above it)
		P(S::Cylinder, FVector(0, 0, H * 0.55f), FVector(D * 0.86f, D * 0.86f, 1.2f), FRotator::ZeroRotator, ContainerColor * 0.75f);  // glaze band
		break;
	}
	case EMarsPlanterStyle::Trough:
	{
		// Composite trough on four feet: walls, rolled top cap, a drip line with emitters, a label plate.
		const float Lx = Size.X, Wy = Size.Y, H = Size.Z;
		for (int32 x = -1; x <= 1; x += 2)
		{
			for (int32 y = -1; y <= 1; y += 2)
			{
				P(S::Box, FVector(x * (Lx * 0.5f - 6.0f), y * (Wy * 0.5f - 5.0f), 4.0f), FVector(6.0f, 6.0f, 8.0f), FRotator::ZeroRotator, PlDark, true);
			}
		}
		P(S::Box, FVector(0, 0, 8.0f + (H - 8.0f) * 0.5f), FVector(Lx, Wy, H - 8.0f), FRotator::ZeroRotator, ContainerColor, true);        // body
		P(S::Box, FVector(0, 0, H - 0.5f), FVector(Lx + 2.0f, Wy + 2.0f, 2.0f), FRotator::ZeroRotator, ContainerColor * 0.85f);           // top cap
		P(S::Box, FVector(0, -Wy * 0.5f - 0.6f, H * 0.55f), FVector(Lx - 10.0f, 1.0f, 3.0f), FRotator::ZeroRotator, ContainerColor * 0.7f); // moulded rib
		P(S::Box, FVector(Lx * 0.32f, -Wy * 0.5f - 0.8f, H * 0.72f), FVector(18.0f, 0.6f, 6.0f), FRotator::ZeroRotator, FLinearColor(0.92f, 0.92f, 0.9f)); // label
		P(S::Box, FVector(Lx * 0.32f, -Wy * 0.5f - 1.0f, H * 0.72f + 1.5f), FVector(14.0f, 0.4f, 1.0f), FRotator::ZeroRotator, FLinearColor(0.1f, 0.45f, 0.2f));
		P(S::Cylinder, FVector(0, Wy * 0.25f, H + 2.5f), FVector(1.2f, 1.2f, Lx - 8.0f), FRotator(90.0f, 0, 0), PlDark);                      // drip line
		for (float X = -Lx * 0.5f + 14.0f; X < Lx * 0.5f - 10.0f; X += 22.0f)
		{
			P(S::Box, FVector(X, Wy * 0.25f, H + 1.6f), FVector(1.6f, 1.6f, 1.2f), FRotator::ZeroRotator, PlDrip);                       // emitters
		}
		break;
	}
	default:
	{
		// Raised bed: corner posts, three courses of planks per side with shadow gaps, soil fill, irrigation riser.
		const float Lx = Size.X, Wy = Size.Y, H = Size.Z;
		const FLinearColor PlPlank = ContainerColor;
		for (int32 x = -1; x <= 1; x += 2)
		{
			for (int32 y = -1; y <= 1; y += 2)
			{
				P(S::Box, FVector(x * (Lx * 0.5f - 3.0f), y * (Wy * 0.5f - 3.0f), H * 0.5f + 1.0f), FVector(7.0f, 7.0f, H + 2.0f), FRotator::ZeroRotator, PlSteel, true);
				P(S::Box, FVector(x * (Lx * 0.5f - 3.0f), y * (Wy * 0.5f - 3.0f), H + 2.4f), FVector(8.0f, 8.0f, 1.0f), FRotator::ZeroRotator, AMarsPropBuilder::ScaleRGB(PlSteel, 0.8f)); // post cap
			}
		}
		const float Course = (H - 2.0f) / 3.0f;
		for (int32 c = 0; c < 3; ++c)
		{
			const float Z = 1.0f + Course * (c + 0.5f);
			const FLinearColor PlTone = PlPlank * (0.92f + 0.05f * c);
			for (int32 y = -1; y <= 1; y += 2)
			{
				P(S::Box, FVector(0, y * (Wy * 0.5f - 2.0f), Z), FVector(Lx - 8.0f, 4.0f, Course - 1.2f), FRotator::ZeroRotator, PlTone, true);
			}
			for (int32 x = -1; x <= 1; x += 2)
			{
				P(S::Box, FVector(x * (Lx * 0.5f - 2.0f), 0, Z), FVector(4.0f, Wy - 8.0f, Course - 1.2f), FRotator::ZeroRotator, PlTone, true);
			}
		}
		P(S::Box, FVector(0, 0, Top * 0.5f), FVector(Lx - 8.0f, Wy - 8.0f, Top), FRotator::ZeroRotator, FLinearColor(0.14f, 0.09f, 0.06f));  // soil fill
		P(S::Cylinder, FVector(-Lx * 0.5f + 12.0f, 0, Top + 10.0f), FVector(1.6f, 1.6f, 20.0f), FRotator::ZeroRotator, PlDark);                 // irrigation riser
		P(S::Cylinder, FVector(0, 0, Top + 1.2f), FVector(1.2f, 1.2f, Lx - 16.0f), FRotator(90.0f, 0, 0), PlDark);                            // soaker hose
		P(S::Box, FVector(-Lx * 0.5f + 12.0f, 0, Top + 20.5f), FVector(4.0f, 2.5f, 2.0f), FRotator::ZeroRotator, PlDrip);                    // valve
		break;
	}
	}
	AMarsPropBuilder::AddContactShadow(Root, 20.0f);
}

void AMarsHydroponicPlanter::BeginPlay()
{
	Super::BeginPlay();
	FMarsFloraBuilder Flora(Root, Seed ^ static_cast<int32>(GetTypeHash(GetActorLocation()) & 0x7fffffff));
	const float Top = SoilTop();
	if (Style == EMarsPlanterStyle::Pot)
	{
		Flora.AddSoil(FVector(0, 0, Top), Size.X * 0.42f);
		Flora.AddPlant(Species, FVector(0, 0, Top), PlantScale);
		Flora.Commit();
		return;
	}
	const float Inset = Style == EMarsPlanterStyle::Trough ? 3.0f : 8.0f;
	Flora.AddSoilBed(FVector(0, 0, Top + 0.2f), FVector2D(Size.X - Inset * 2.0f, Size.Y - Inset * 2.0f));
	// Planted close, the way a crew packs every square centimetre of a bed.
	const float Gap = (bMixSpecies ? (Spacing(Species) + Spacing(SecondSpecies)) * 0.5f : Spacing(Species)) * PlantScale * 0.85f;
	const int32 Cols = FMath::Max(FMath::FloorToInt((Size.X - Inset * 2.0f) / Gap), 1);
	const int32 RowsY = Size.Y >= 70.0f ? 2 : 1;
	int32 Index = 0;
	for (int32 r = 0; r < RowsY; ++r)
	{
		const float Y = RowsY == 1 ? 0.0f : (r == 0 ? -0.22f : 0.22f) * Size.Y;
		for (int32 c = 0; c < Cols; ++c)
		{
			const float X = -0.5f * (Cols - 1) * Gap + c * Gap + (r % 2) * Gap * 0.5f;
			if (FMath::Abs(X) > Size.X * 0.5f - Inset - 4.0f)
			{
				continue;
			}
			const EMarsFlora Plant = bMixSpecies && (Index % 2 == 1) ? SecondSpecies : Species;
			Flora.AddPlant(Plant, FVector(X, Y, Top + 0.3f), PlantScale);
			++Index;
		}
	}
	Flora.Commit();
}
