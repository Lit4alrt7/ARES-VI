#include "World/MarsCargoCrate.h"

#include "Audio/MarsAudioManager.h"
#include "Player/MarsCharacter.h"
#include "Props/MarsPropBuilder.h"
#include "Components/BoxComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/World.h"

namespace
{
	const FRotator CrateAlongX(90.0f, 0.0f, 0.0f);
	const FRotator CrateAlongY(0.0f, 0.0f, 90.0f);
}

AMarsCargoCrate::AMarsCargoCrate()
{
	PrimaryActorTick.bCanEverTick = false;

	Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
	Box->SetBoxExtent(FVector(34.0f, 24.0f, 20.0f));
	Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Box->SetCollisionResponseToAllChannels(ECR_Ignore);
	Box->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	SetRootComponent(Box);

	Model = CreateDefaultSubobject<USceneComponent>(TEXT("Model"));
	Model->SetupAttachment(Box);
	Model->SetRelativeLocation(FVector(0.0f, 0.0f, -20.0f)); // model origin sits on the floor

	Label = CreateDefaultSubobject<UTextRenderComponent>(TEXT("Label"));
	Label->SetupAttachment(Model);
	Label->SetHorizontalAlignment(EHTA_Center);
	Label->SetVerticalAlignment(EVRTA_TextCenter);
	Label->SetWorldSize(3.2f);
	Label->SetTextRenderColor(FColor(255, 90, 60));
	Label->SetCastShadow(false);
}

void AMarsCargoCrate::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	BuildModel();
}

FString AMarsCargoCrate::SampleName(EMarsItemType Item)
{
	return Item == EMarsItemType::IceCoreSample ? TEXT("ice core") : Item == EMarsItemType::DeepCoreSample ? TEXT("deep core") : TEXT("sample");
}

FString AMarsCargoCrate::CrateLabel(EMarsItemType Item)
{
	return Item == EMarsItemType::DeepCoreSample ? TEXT("BIOHAZARD 3  //  XS-DEEP  //  LIVE") : TEXT("BIOHAZARD 2  //  XS-ICE  //  -40 C");
}

AMarsCargoCrate* AMarsCargoCrate::SpawnCrate(UWorld* World, const FTransform& Xf, EMarsItemType Item, bool bInCrated, bool bInHeldView)
{
	if (!World)
	{
		return nullptr;
	}
	AMarsCargoCrate* Crate = World->SpawnActorDeferred<AMarsCargoCrate>(AMarsCargoCrate::StaticClass(), Xf, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Crate)
	{
		return nullptr;
	}
	Crate->ItemType = Item;
	Crate->bCrated = bInCrated;
	Crate->bHeldView = bInHeldView;
	Crate->FinishSpawning(Xf);
	return Crate;
}

void AMarsCargoCrate::BuildModel()
{
	using S = EMarsPropShape;
	USceneComponent* M = Model;
	const float Glow = bHeldView ? 0.12f : 0.0f; // carried copy: a touch of self-illumination so it reads in dark modules
	auto P = [&](USceneComponent* Parent, S Shape, const FVector& L, const FVector& Sz, const FRotator& R, const FLinearColor& C, float E = 0.0f)
	{
		return AMarsPropBuilder::AddPart(Parent, Shape, L, Sz, R, C, FMath::Max(E, Glow), false, NAME_None);
	};
	const FLinearColor CrAlu(0.62f, 0.63f, 0.65f);
	const FLinearColor CrDark(0.07f, 0.07f, 0.08f);
	const FLinearColor CrHazard(0.95f, 0.72f, 0.08f);

	float HalfLength = 33.0f;
	if (!bCrated)
	{
		// Open sample tray: aluminium channel with lips, end caps and carry handles; the core lies in it.
		P(M, S::Box, FVector(0, 0, 3), FVector(66, 22, 4), FRotator::ZeroRotator, CrAlu);
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			P(M, S::Box, FVector(0, Side * 10.5f, 7), FVector(66, 2, 9), FRotator::ZeroRotator, CrAlu);
			P(M, S::Box, FVector(Side * 32.0f, 0, 7), FVector(2, 22, 9), FRotator::ZeroRotator, CrAlu);
			P(M, S::Cylinder, FVector(Side * 36.0f, 0, 9), FVector(2.4f, 2.4f, 18), CrateAlongY, CrDark);              // handles
			P(M, S::Box, FVector(Side * 35.0f, 0, 9), FVector(3, 2, 8), FRotator::ZeroRotator, CrDark);
		}
		if (ItemType == EMarsItemType::IceCoreSample)
		{
			P(M, S::Cylinder, FVector(0, 0, 13), FVector(14, 14, 60), CrateAlongX, FLinearColor(0.72f, 0.86f, 0.96f, 0.6f), 0.2f); // clear ice
			P(M, S::Cylinder, FVector(0, 0, 13), FVector(6, 6, 58), CrateAlongX, FLinearColor(0.55f, 0.7f, 0.85f));               // brine channel
			for (int32 f = 0; f < 5; ++f)
			{
				P(M, S::Box, FVector(-24.0f + f * 12.0f, 3.0f - (f % 2) * 6.0f, 19), FVector(3, 2, 1), FRotator(0, f * 30.0f, 0), FLinearColor(0.95f, 0.97f, 1.0f)); // frost
			}
		}
		else
		{
			P(M, S::Cylinder, FVector(0, 0, 13), FVector(14, 14, 60), CrateAlongX, FLinearColor(0.38f, 0.21f, 0.12f));            // brine-lens core
			for (int32 b = 0; b < 4; ++b)
			{
				P(M, S::Cylinder, FVector(-21.0f + b * 14.0f, 0, 13), FVector(14.6f, 14.6f, 3), CrateAlongX, b % 2 == 0 ? FLinearColor(0.55f, 0.36f, 0.2f) : FLinearColor(0.2f, 0.12f, 0.08f));
			}
			P(M, S::Box, FVector(10, 0, 20.5f), FVector(5, 3, 1), FRotator::ZeroRotator, FLinearColor(0.35f, 0.9f, 0.4f), 1.2f);  // something alive, faintly
		}
		Label->SetVisibility(false);
	}
	else
	{
		// Pressurised containment crate: white shell, black corner guards, hazard band, lid seam with clamps,
		// pressure valve, end handles, lit digital label and a status LED.
		HalfLength = 31.0f;
		P(M, S::Box, FVector(0, 0, 17), FVector(60, 42, 34), FRotator::ZeroRotator, FLinearColor(0.78f, 0.79f, 0.77f));
		for (int32 SX = -1; SX <= 1; SX += 2)
		{
			for (int32 SY = -1; SY <= 1; SY += 2)
			{
				P(M, S::Box, FVector(SX * 28.5f, SY * 19.5f, 17), FVector(5, 5, 35), FRotator::ZeroRotator, CrDark);              // corner guards
			}
			P(M, S::Cylinder, FVector(SX * 32.5f, 0, 24), FVector(2.6f, 2.6f, 22), CrateAlongY, CrDark);                          // end handles
			P(M, S::Box, FVector(SX * 31.5f, 0, 24), FVector(3, 26, 4), FRotator::ZeroRotator, FLinearColor(0.3f, 0.31f, 0.33f));
		}
		for (int32 s = 0; s < 6; ++s)
		{
			P(M, S::Box, FVector(-25.0f + s * 10.0f, 0, 8), FVector(5, 42.6f, 5), FRotator(0, 0, 0), s % 2 == 0 ? CrHazard : CrDark);   // hazard band
		}
		P(M, S::Box, FVector(0, 0, 28), FVector(56, 42.6f, 1.2f), FRotator::ZeroRotator, CrDark);                                  // lid seam
		for (int32 c = -1; c <= 1; c += 2)
		{
			for (int32 Side = -1; Side <= 1; Side += 2)
			{
				P(M, S::Box, FVector(c * 16.0f, Side * 21.8f, 28), FVector(6, 1.6f, 6), FRotator::ZeroRotator, FLinearColor(0.55f, 0.56f, 0.58f)); // clamps
			}
		}
		P(M, S::Cylinder, FVector(-14, 8, 35.5f), FVector(5, 5, 3), FRotator::ZeroRotator, FLinearColor(0.75f, 0.12f, 0.08f));  // pressure valve
		P(M, S::Box, FVector(6, -21.6f, 18), FVector(22, 0.8f, 11), FRotator::ZeroRotator, FLinearColor(0.02f, 0.08f, 0.1f), 0.8f); // digital label screen
		P(M, S::Box, FVector(19, -21.6f, 25), FVector(2, 0.8f, 2), FRotator::ZeroRotator, FLinearColor(0.2f, 1.0f, 0.35f), 5.0f);   // seal LED
		Label->SetVisibility(true);
		Label->SetText(FText::FromString(CrateLabel(ItemType)));
		Label->SetRelativeLocationAndRotation(FVector(6, -22.3f, 18), FRotator(0.0f, -90.0f, 0.0f));
		Label->SetWorldSize(2.0f);
	}

	if (bHeldView)
	{
		// Both gloves grip the ends; forearms run back toward you.
		const FLinearColor Suit(0.86f, 0.86f, 0.84f);
		const FLinearColor Glove(0.32f, 0.33f, 0.35f);
		const float GripZ = bCrated ? 24.0f : 9.0f;
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			const FVector Hand(Side * (HalfLength + 4.0f), 0.0f, GripZ);
			const FVector Elbow(Side * (HalfLength - 4.0f), 46.0f, GripZ - 26.0f);
			P(M, S::Box, Hand, FVector(9, 12, 12), FRotator::ZeroRotator, Glove);
			const FVector Mid = (Hand + Elbow) * 0.5f;
			P(M, S::Box, Mid, FVector((Elbow - Hand).Size(), 11, 11), FRotationMatrix::MakeFromX(Elbow - Hand).Rotator(), Suit);
			P(M, S::Cylinder, Hand + (Elbow - Hand).GetSafeNormal() * 7.0f, FVector(13, 13, 4), FRotationMatrix::MakeFromZ(Elbow - Hand).Rotator(), FLinearColor(0.48f, 0.49f, 0.5f)); // wrist ring
		}
		Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		for (UActorComponent* C : GetComponents())
		{
			if (UPrimitiveComponent* Prim = Cast<UPrimitiveComponent>(C))
			{
				Prim->SetCastShadow(false);
			}
		}
	}
	else
	{
		AMarsPropBuilder::AddHardSurfaceDetail(M);
	}
}

void AMarsCargoCrate::Interact_Implementation(AMarsCharacter* C)
{
	if (!C || bHeldView)
	{
		return;
	}
	if (C->IsCarrying())
	{
		C->ShowNotification(FText::FromString(TEXT("HANDS FULL - SET THE OTHER ONE DOWN FIRST (X)")), 2.0f);
		return;
	}
	if (C->BeginCarry(ItemType, bCrated))
	{
		Destroy();
	}
}

FText AMarsCargoCrate::GetInteractionPrompt_Implementation(AMarsCharacter* C) const
{
	return FText::FromString(FString::Printf(TEXT("[E] Pick up the %s %s (two hands)"), bCrated ? TEXT("sealed") : TEXT("raw"),
		*(SampleName(ItemType) + (bCrated ? TEXT(" crate") : TEXT(" tray")))));
}
