#include "Hallucination/HallucinationPhantom.h"
#include "Core/MarsHints.h"

#include "Audio/MarsAudioManager.h"
#include "Player/MarsCharacter.h"
#include "Player/PlayerBiometricsComponent.h"
#include "Props/MarsPropBuilder.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	const FLinearColor Skin(0.02f, 0.018f, 0.025f);
	const FLinearColor EyeColor(1.0f, 0.85f, 0.7f);
	constexpr float CapsuleRadius = 45.0f;
	constexpr float CapsuleHeight = 230.0f;
}

AHallucinationPhantom::AHallucinationPhantom()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void AHallucinationPhantom::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	BuildCreature();
}

void AHallucinationPhantom::BuildCreature()
{
	using S = EMarsPropShape;
	EyeParts.Reset();
	BodyParts.Reset();
	TwitchParts.Reset();
	TwitchBase.Reset();
	USceneComponent* Root = GetRootComponent();

	// Necrotic, sinewy, half-fused with the remains of an Ares suit.
	const FLinearColor Flesh(0.56f, 0.54f, 0.48f);
	const FLinearColor Bruise(0.3f, 0.23f, 0.26f);
	const FLinearColor Bone(0.78f, 0.74f, 0.64f);
	const FLinearColor Sinew(0.48f, 0.17f, 0.15f);
	const FLinearColor Wet(0.06f, 0.02f, 0.02f);
	const FLinearColor Rust(0.42f, 0.2f, 0.09f);
	const FLinearColor SuitWhite(0.55f, 0.55f, 0.52f);

	auto Part = [&](USceneComponent* Parent, S Shape, const FVector& Loc, const FVector& Size, const FRotator& Rot, const FLinearColor& Col, float Emissive = 0.02f)
	{
		UStaticMeshComponent* C = AMarsPropBuilder::AddPart(Parent, Shape, Loc, Size, Rot, Col, Emissive, false);
		if (C)
		{
			C->SetCastShadow(false);
			BodyParts.Add(C);
		}
		return C;
	};
	auto Twitchy = [&](USceneComponent* Parent, const FVector& Loc, const FRotator& Rot)
	{
		USceneComponent* P = AMarsPropBuilder::AddPivot(Parent, Loc, Rot, NAME_None);
		if (P)
		{
			TwitchParts.Add(P);
			TwitchBase.Add(Rot);
		}
		return P;
	};

	BodyPivot = AMarsPropBuilder::AddPivot(Root, FVector::ZeroVector, FRotator::ZeroRotator, NAME_None);

	// Digitigrade legs: stringy thighs with exposed tendons, splintered shins, long split toes; one rusted boot shell.
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		const float Y = Side * 16.0f;
		Part(BodyPivot, S::Cylinder, FVector(8, Y, 95), FVector(9, 9, 70), FRotator(-20, 0, 0), Flesh);
		Part(BodyPivot, S::Box, FVector(12, Y + Side * 4.0f, 95), FVector(2.0f, 2.0f, 66), FRotator(-20, 0, 0), Sinew);
		Part(BodyPivot, S::Cone, FVector(16, Y, 62), FVector(5, 5, 10), FRotator(-80, 0, 0), Bone);                       // knee spur
		Part(BodyPivot, S::Cylinder, FVector(-4, Y, 40), FVector(5.5f, 5.5f, 70), FRotator(25, 0, 0), Bruise);
		Part(BodyPivot, S::Box, FVector(-8, Y, 44), FVector(1.5f, 1.5f, 60), FRotator(25, 0, 0), Bone);
		for (int32 t = -1; t <= 1; ++t)
		{
			Part(BodyPivot, S::Cylinder, FVector(12, Y + t * 3.5f, 3), FVector(2.2f, 2.2f, 30), FRotator(-90, 0, t * 8.0f), Flesh);
			Part(BodyPivot, S::Cone, FVector(28, Y + t * 4.5f, 2), FVector(2.5f, 2.5f, 6), FRotator(-90, 0, 0), Bone);       // claws
		}
		if (Side > 0)
		{
			Part(BodyPivot, S::Box, FVector(4, Y, 12), FVector(18, 11, 14), FRotator(0, 0, 8), Rust);                         // boot shell
		}
	}

	// Pelvis and an emaciated, too-long torso: vertebrae ridge, ribcage split open over a wet cavity.
	Part(BodyPivot, S::Box, FVector(4, 0, 128), FVector(18, 34, 12), FRotator(-10, 0, 0), Bone);
	Part(BodyPivot, S::Cylinder, FVector(8, 0, 160), FVector(30, 24, 70), FRotator(-28, 0, 0), AMarsPropBuilder::ScaleRGB(Flesh, 0.9f));
	Part(BodyPivot, S::Sphere, FVector(18, 0, 165), FVector(16, 20, 40), FRotator(-28, 0, 0), Wet);                        // cavity
	for (int32 i = 0; i < 7; ++i)
	{
		Part(BodyPivot, S::Box, FVector(-12.0f + i * 4.5f, 0, 132.0f + i * 12.0f), FVector(6, 8, 6), FRotator(-28, 0, 0), Bone);  // vertebrae
	}
	for (int32 r = 0; r < 5; ++r)
	{
		const float Z = 145.0f + r * 11.0f;
		const float X = 16.0f + r * 4.5f;
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			// Ribs flare outward - the chest was pulled open from inside.
			Part(BodyPivot, S::Box, FVector(X, Side * 13.0f, Z), FVector(2.0f, 18.0f, 2.2f), FRotator(-28, Side * (35.0f + r * 6.0f), Side * 20.0f), Bone);
			Part(BodyPivot, S::Box, FVector(X + 8.0f, Side * 22.0f, Z + 3.0f), FVector(2.0f, 10.0f, 2.0f), FRotator(-20, Side * 75.0f, 0), Bone);
		}
	}
	// Tendrils writhing out of the chest cavity.
	for (int32 k = 0; k < 4; ++k)
	{
		USceneComponent* T = Twitchy(BodyPivot, FVector(22, -6.0f + k * 4.0f, 158.0f + k * 5.0f), FRotator(-60.0f + k * 15.0f, -30.0f + k * 20.0f, 0));
		for (int32 seg = 0; seg < 3; ++seg)
		{
			Part(T, S::Cylinder, FVector(0, 0, 8.0f + seg * 14.0f), FVector(2.5f - seg * 0.6f, 2.5f - seg * 0.6f, 15.0f), FRotator(seg * 12.0f, 0, seg * 9.0f), Sinew, 0.1f);
		}
	}
	// Fused suit fragments: torn chest plate, collar ring, a dangling hose.
	Part(BodyPivot, S::Box, FVector(18, -16, 175), FVector(5, 18, 26), FRotator(-28, -20, 12), SuitWhite);
	Part(BodyPivot, S::Box, FVector(19.5f, -16, 175), FVector(1, 14, 3), FRotator(-28, -20, 12), FLinearColor(0.2f, 0.7f, 0.9f), 1.5f); // dead suit light
	Part(BodyPivot, S::Cylinder, FVector(20, 0, 198), FVector(26, 26, 4), FRotator(-20, 0, 6), Rust);                    // collar ring
	Part(BodyPivot, S::Cylinder, FVector(14, 18, 150), FVector(3, 3, 50), FRotator(30, 0, -25), FLinearColor(0.1f, 0.1f, 0.11f)); // hose

	// Neck: long, corded.
	Part(BodyPivot, S::Cylinder, FVector(26, 0, 205), FVector(7, 7, 22), FRotator(-40, 0, 0), AMarsPropBuilder::ScaleRGB(Flesh, 0.85f));
	Part(BodyPivot, S::Box, FVector(29, 3, 205), FVector(1.5f, 1.5f, 22), FRotator(-40, 0, 0), Sinew);

	// Head: stretched skull, sunken sockets with small wet reflective eyes, dislocated hanging jaw, needle teeth.
	HeadPivot = AMarsPropBuilder::AddPivot(BodyPivot, FVector(34, 0, 214), FRotator(0, 0, 0), NAME_None);
	Part(HeadPivot, S::Sphere, FVector(4, 0, 8), FVector(24, 20, 36), FRotator(-15, 0, 0), Flesh);
	Part(HeadPivot, S::Sphere, FVector(-4, 0, 18), FVector(18, 16, 22), FRotator(-15, 0, 0), Bruise);                    // swollen crown
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		Part(HeadPivot, S::Sphere, FVector(14, Side * 6.0f, 10), FVector(7.0f, 6.5f, 6.0f), FRotator::ZeroRotator, Wet);   // socket
		if (UStaticMeshComponent* Eye = Part(HeadPivot, S::Sphere, FVector(15.5f, Side * 6.0f, 10), FVector(2.6f, 2.6f, 2.0f), FRotator::ZeroRotator, EyeColor, 6.0f))
		{
			EyeParts.Add(Eye);
		}
	}
	USceneComponent* Jaw = Twitchy(HeadPivot, FVector(10, 2, -6), FRotator(38, 8, -12));
	if (Jaw)
	{
		Part(Jaw, S::Box, FVector(8, 0, -6), FVector(16, 13, 4), FRotator::ZeroRotator, AMarsPropBuilder::ScaleRGB(Flesh, 0.8f));
		for (int32 t = 0; t < 6; ++t)
		{
			Part(Jaw, S::Cone, FVector(14.0f - t * 1.2f, -5.0f + t * 2.0f, -3.0f), FVector(1.2f, 1.2f, 4.0f), FRotator::ZeroRotator, Bone, 0.1f);
		}
	}
	for (int32 t = 0; t < 7; ++t)
	{
		Part(HeadPivot, S::Cone, FVector(16.0f, -6.0f + t * 2.0f, -2.0f), FVector(1.1f, 1.1f, 4.5f), FRotator(180, 0, 0), Bone, 0.1f);  // upper teeth
	}
	Part(HeadPivot, S::Box, FVector(12, -9, 0), FVector(8, 1.5f, 10), FRotator(0, -20, 0), Wet);                         // split cheek

	// Arms that hang far too low; elongated three-jointed fingers that never stop moving.
	ArmL = AMarsPropBuilder::AddPivot(BodyPivot, FVector(24, -26, 195), FRotator::ZeroRotator, NAME_None);
	ArmR = AMarsPropBuilder::AddPivot(BodyPivot, FVector(24, 26, 195), FRotator::ZeroRotator, NAME_None);
	for (USceneComponent* Arm : { ArmL.Get(), ArmR.Get() })
	{
		if (!Arm)
		{
			continue;
		}
		Part(Arm, S::Cylinder, FVector(4, 0, -45), FVector(6.5f, 6.5f, 90), FRotator(8, 0, 0), Flesh);
		Part(Arm, S::Box, FVector(7, 3, -45), FVector(1.6f, 1.6f, 84), FRotator(8, 0, 0), Sinew);
		Part(Arm, S::Sphere, FVector(9, 0, -90), FVector(9, 9, 9), FRotator::ZeroRotator, Bone);                           // elbow knot
		Part(Arm, S::Cylinder, FVector(12, 0, -130), FVector(4.5f, 4.5f, 80), FRotator(-6, 0, 0), Bruise);
		for (int32 f = -2; f <= 1; ++f)
		{
			USceneComponent* Finger = Twitchy(Arm, FVector(14, f * 2.8f, -172), FRotator(-10, f * 7.0f, f * 6.0f));
			for (int32 j = 0; j < 3; ++j)
			{
				Part(Finger, S::Cylinder, FVector(0, 0, -6.0f - j * 11.0f), FVector(1.6f - j * 0.3f, 1.6f - j * 0.3f, 12.0f), FRotator(j * 8.0f, 0, 0), Flesh, 0.03f);
			}
			Part(Finger, S::Cone, FVector(2, 0, -40), FVector(1.4f, 1.4f, 5.0f), FRotator(180, 0, 0), Bone, 0.05f);           // claw
		}
	}
	// Spinal tendrils over the shoulders.
	for (int32 k = 0; k < 3; ++k)
	{
		USceneComponent* T = Twitchy(BodyPivot, FVector(-14, -10.0f + k * 10.0f, 195), FRotator(-140.0f + k * 10.0f, k * 30.0f - 30.0f, 0));
		for (int32 seg = 0; seg < 4; ++seg)
		{
			Part(T, S::Cylinder, FVector(0, 0, 10.0f + seg * 16.0f), FVector(3.0f - seg * 0.5f, 3.0f - seg * 0.5f, 17.0f), FRotator(seg * 10.0f, 0, seg * 8.0f), Bruise, 0.03f);
		}
	}
}

void AHallucinationPhantom::InitPhantom(APawn* InViewer, float InIntensity)
{
	Viewer = InViewer;
	Intensity = FMath::Clamp(InIntensity, 0.0f, 1.0f);
	Lifetime = FMath::FRandRange(8.0f, 13.0f);
	const FVector Rand = FVector(FMath::FRandRange(-1.0f, 1.0f), FMath::FRandRange(-1.0f, 1.0f), 0.0f).GetSafeNormal();
	StalkDir = Rand.IsNearlyZero() ? FVector::ForwardVector : Rand;
}

void AHallucinationPhantom::SetGlow(float Eyes, float Body)
{
	for (UStaticMeshComponent* E : EyeParts)
	{
		if (UMaterialInstanceDynamic* MID = E ? Cast<UMaterialInstanceDynamic>(E->GetMaterial(0)) : nullptr)
		{
			MID->SetVectorParameterValue(TEXT("EmissiveColor"), EyeColor * Eyes);
		}
	}
}

bool AHallucinationPhantom::IsViewerLookingAtMe(float& OutDistance) const
{
	const APawn* V = Viewer.Get();
	if (!V)
	{
		OutDistance = 1e9f;
		return false;
	}
	FVector Eye;
	FRotator View;
	V->GetActorEyesViewPoint(Eye, View);
	const FVector ToMe = GetActorLocation() + FVector(0, 0, 150.0f) - Eye;
	OutDistance = ToMe.Size();
	return FVector::DotProduct(View.Vector(), ToMe.GetSafeNormal()) > 0.94f;
}

void AHallucinationPhantom::InitFeedGhost(const FVector& LensLocation, float Seconds)
{
	State = EState::FeedGhost;
	FeedLens = LensLocation;
	Lifetime = Seconds;
	Age = 0.0f;
	TArray<UPrimitiveComponent*> Prims;
	GetComponents<UPrimitiveComponent>(Prims);
	for (UPrimitiveComponent* P : Prims)
	{
		P->SetVisibleInSceneCaptureOnly(true);
	}
	SetGlow(9.0f, 0.0f);
}

void AHallucinationPhantom::InitVentCrawler(APawn* InViewer, float InIntensity, const FVector& CeilingPoint, const FVector& FloorPoint)
{
	Viewer = InViewer;
	Intensity = FMath::Clamp(InIntensity, 0.0f, 1.0f);
	bStalker = true;
	Lifetime = FMath::FRandRange(26.0f, 38.0f);
	CrawlFrom = CeilingPoint;
	CrawlTo = FloorPoint;
	State = EState::Crawling;
	StateTime = 0.0f;
	SetActorLocationAndRotation(CeilingPoint, FRotator(0.0f, (FloorPoint - CeilingPoint).Rotation().Yaw, 180.0f));
}

void AHallucinationPhantom::InitStalker(APawn* InViewer, float InIntensity)
{
	InitPhantom(InViewer, InIntensity);
	bStalker = true;
	Lifetime = FMath::FRandRange(24.0f, 36.0f);
}

void AHallucinationPhantom::InitVentAmbush(APawn* InViewer, float InIntensity)
{
	InitPhantom(InViewer, FMath::Max(InIntensity, 0.6f));
	bStalker = true;
	Lifetime = 16.0f;
	SetActorScale3D(FVector(0.6f));
	State = EState::Staring;
	StateTime = 0.0f;
	UnwatchedTime = 0.0f;
	SetGlow(10.0f, 0.0f);
}

void AHallucinationPhantom::InitRoadGhost(APawn* InViewer, float Seconds)
{
	Viewer = InViewer;
	Intensity = 0.5f;
	Lifetime = Seconds;
	State = EState::RoadGhost;
	StateTime = 0.0f;
	SetGlow(10.0f, 0.0f);
}

void AHallucinationPhantom::Strike()
{
	MarsHints::Trigger(this, TEXT("PhantomHit"));
	// It was never there - but the body believes it: heart-rate spike, tunnel vision, stamina collapse,
	// accumulated trauma that kills if the underlying condition stays untreated.
	if (AMarsCharacter* C = Cast<AMarsCharacter>(Viewer.Get()))
	{
		if (UPlayerBiometricsComponent* Bio = C->GetBiometrics())
		{
			const float Neglect = FMath::Max(Bio->GetNeglect01(), Bio->NarrativeEscalation * 0.5f);
			Bio->ApplyPsychosomaticShock(0.1f + 0.38f * Neglect);
			C->AddCameraShake(2.2f);
			C->ShowNotification(FText::FromString(Neglect > 0.45f
				? TEXT("!! PSYCHOSOMATIC STRIKE - HEART RATE CRITICAL - TREAT YOUR CONDITION (MED-BAY / SERUM) !!")
				: TEXT("PSYCHOSOMATIC SHOCK - IT WAS NOT REAL. YOUR HEART DOES NOT KNOW THAT.")), 4.0f);
		}
		if (UMarsAudioManager* Audio = C->GetAudioManager())
		{
			Audio->PlayPhantomShriek(GetActorLocation());
			Audio->SpikeTinnitus(0.08f);
		}
	}
}

void AHallucinationPhantom::InitPeeker(APawn* InViewer, float InIntensity, const FVector& LeanDirection)
{
	Viewer = InViewer;
	Intensity = FMath::Clamp(InIntensity, 0.0f, 1.0f);
	Lifetime = FMath::FRandRange(5.0f, 8.0f);
	LeanDir = LeanDirection.GetSafeNormal2D();
	PeekBase = GetActorLocation();
	State = EState::Peeking;
	StateTime = 0.0f;
}

bool AHallucinationPhantom::IsViewerLookingDirectly(float CosAngle) const
{
	const APawn* V = Viewer.Get();
	if (!V)
	{
		return false;
	}
	FVector Eye;
	FRotator View;
	V->GetActorEyesViewPoint(Eye, View);
	const FVector ToMe = (GetActorLocation() + FVector(0, 0, 150.0f) - Eye).GetSafeNormal();
	return FVector::DotProduct(View.Vector(), ToMe) > CosAngle;
}

bool AHallucinationPhantom::TestSegment(const FVector& Start, const FVector& End) const
{
	if (State == EState::Collapsing || State == EState::Vanishing || State == EState::FeedGhost || State == EState::Scuttling)
	{
		return false;
	}
	if (State == EState::Crawling)
	{
		// Upside down / on the wall: test against its current body span.
		FVector P1, P2;
		FMath::SegmentDistToSegmentSafe(Start, End, GetActorLocation() - FVector(0, 0, 40.0f), GetActorLocation() + FVector(0, 0, 160.0f), P1, P2);
		return FVector::Dist(P1, P2) < CapsuleRadius * 1.3f;
	}
	// Closest distance between the bullet segment and the creature's vertical axis.
	const FVector A = GetActorLocation() + FVector(0, 0, 20.0f);
	const FVector B = GetActorLocation() + FVector(0, 0, CapsuleHeight);
	FVector P1, P2;
	FMath::SegmentDistToSegmentSafe(Start, End, A, B, P1, P2);
	return FVector::Dist(P1, P2) < CapsuleRadius;
}

void AHallucinationPhantom::Awaken()
{
	if (State == EState::Collapsing)
	{
		return;
	}
	State = EState::Collapsing;
	StateTime = 0.0f;
	bAshSpawned = false;
	SetActorScale3D(FVector(1.0f));
	SetActorRotation(FRotator(0.0f, GetActorRotation().Yaw, 0.0f));

	if (AMarsCharacter* C = Cast<AMarsCharacter>(Viewer.Get()))
	{
		if (UPlayerBiometricsComponent* Bio = C->GetBiometrics())
		{
			Bio->ApplyAwakeningClarity();
		}
		if (UMarsAudioManager* Audio = C->GetAudioManager())
		{
			// It screams as it comes apart.
			Audio->PlayPhantomShriek(GetActorLocation());
			Audio->PlayCherenkovZap(1.0f);
			Audio->PlayWetClicks(GetActorLocation());
		}
		C->ShowNotification(FText::FromString(TEXT("...there was nothing there.")), 3.0f);
	}
}

void AHallucinationPhantom::SpawnAsh()
{
	AshParts.Reset();
	AshVelocity.Reset();
	for (int32 i = 0; i < 46; ++i)
	{
		const FVector Pos(FMath::FRandRange(-25.0f, 30.0f), FMath::FRandRange(-25.0f, 25.0f), FMath::FRandRange(20.0f, 220.0f));
		const bool bStatic = (i % 5) == 0; // a few bright "static" specks among the ash
		UStaticMeshComponent* Ash = AMarsPropBuilder::AddPart(GetRootComponent(), EMarsPropShape::Box, Pos, FVector(FMath::FRandRange(2.0f, 6.0f)),
			FRotator(FMath::FRandRange(0.0f, 360.0f), FMath::FRandRange(0.0f, 360.0f), 0.0f),
			bStatic ? FLinearColor(0.7f, 0.85f, 1.0f) : FLinearColor(0.01f, 0.01f, 0.012f), bStatic ? 6.0f : 0.0f, false);
		if (Ash)
		{
			Ash->SetCastShadow(false);
			AshParts.Add(Ash);
			AshVelocity.Add(FVector(FMath::FRandRange(-60.0f, 60.0f), FMath::FRandRange(-60.0f, 60.0f), FMath::FRandRange(20.0f, 140.0f)));
		}
	}
}

void AHallucinationPhantom::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	Age += DeltaTime;
	StateTime += DeltaTime;

	// Restless anatomy: fingers, tendrils and the jaw never stop twitching.
	if (State != EState::Collapsing)
	{
		for (int32 i = 0; i < TwitchParts.Num(); ++i)
		{
			if (TwitchParts[i] && TwitchBase.IsValidIndex(i))
			{
				const float Jerk = FMath::FRand() < 0.06f ? FMath::FRandRange(-18.0f, 18.0f) : 0.0f;
				TwitchParts[i]->SetRelativeRotation(TwitchBase[i] + FRotator(FMath::Sin(Age * (5.0f + i)) * 6.0f + Jerk, FMath::Sin(Age * (3.0f + i * 0.7f)) * 5.0f, 0.0f));
			}
		}
	}

	if (State == EState::FeedGhost)
	{
		const FVector To = FeedLens - GetActorLocation();
		SetActorRotation(FRotator(0.0f, To.Rotation().Yaw, 0.0f));
		if (HeadPivot)
		{
			HeadPivot->SetRelativeRotation(FRotator(-FMath::RadiansToDegrees(FMath::Atan2(To.Z - 200.0f, To.Size2D())) * 0.8f, 0, FMath::Sin(Age * 7.0f) * 6.0f));
		}
		if (Age > Lifetime)
		{
			Destroy();
		}
		return;
	}
	if (State == EState::RoadGhost)
	{
		// Standing in the dark ahead of the rover, facing it. The lights reach it - and it is gone.
		const APawn* Rv = Viewer.Get();
		if (Rv)
		{
			const FVector To = Rv->GetActorLocation() - GetActorLocation();
			SetActorRotation(FRotator(0.0f, To.Rotation().Yaw, 0.0f));
			if (To.Size2D() < 2200.0f || Age > Lifetime)
			{
				State = EState::Vanishing;
				StateTime = 0.0f;
			}
		}
		else
		{
			Destroy();
		}
		return;
	}
	if (State == EState::Crawling)
	{
		// Out of the vent upside down, down the wall, flipping upright as it reaches the deck.
		const float T = FMath::Clamp(StateTime / 2.2f, 0.0f, 1.0f);
		const float Ease = T * T * (3.0f - 2.0f * T);
		const FVector Pos = FMath::Lerp(CrawlFrom, CrawlTo, Ease);
		SetActorLocationAndRotation(Pos, FRotator(0.0f, (CrawlTo - CrawlFrom).GetSafeNormal2D().Rotation().Yaw, 180.0f * (1.0f - Ease)));
		SetGlow(6.0f + 4.0f * FMath::Sin(Age * 9.0f), 0.0f);
		if (ArmL) { ArmL->SetRelativeRotation(FRotator(FMath::Sin(Age * 11.0f) * 35.0f, 0, -20.0f)); }
		if (ArmR) { ArmR->SetRelativeRotation(FRotator(-FMath::Sin(Age * 11.0f) * 35.0f, 0, 20.0f)); }
		if (T >= 1.0f)
		{
			SetActorRotation(FRotator(0.0f, GetActorRotation().Yaw, 0.0f));
			State = EState::Stalking;
			StateTime = 0.0f;
		}
		return;
	}
	if (State == EState::Scuttling)
	{
		// Spotted: it skitters back behind the jamb on all fours.
		AddActorWorldOffset(-LeanDir * 650.0f * DeltaTime - FVector(0, 0, 60.0f * DeltaTime));
		SetActorScale3D(FVector(1.0f, 1.0f, FMath::Max(1.0f - StateTime * 1.5f, 0.45f)));
		if (StateTime > 0.45f)
		{
			Destroy();
		}
		return;
	}

	APawn* V = Viewer.Get();
	if (!V)
	{
		Destroy();
		return;
	}
	const FVector ToViewer = V->GetActorLocation() - GetActorLocation();
	const FVector ToViewer2D = FVector(ToViewer.X, ToViewer.Y, 0.0f);
	float Distance = 0.0f;
	const bool bWatched = IsViewerLookingAtMe(Distance);

	// Idle animation: arms sway, head twitches (only while "alive").
	if (State != EState::Collapsing)
	{
		const float Sway = FMath::Sin(Age * 1.7f) * 9.0f;
		if (ArmL) { ArmL->SetRelativeRotation(FRotator(Sway, 0, -6.0f)); }
		if (ArmR) { ArmR->SetRelativeRotation(FRotator(-Sway, 0, 6.0f)); }
		if (HeadPivot)
		{
			const float Twitch = FMath::FRand() < 0.03f ? FMath::FRandRange(-25.0f, 25.0f) : 0.0f;
			HeadPivot->SetRelativeRotation(FRotator(0, 0, FMath::Sin(Age * 0.8f) * 8.0f + Twitch));
		}
	}

	switch (State)
	{
	case EState::Stalking:
	{
		SetActorRotation(FRotator(0.0f, ToViewer2D.Rotation().Yaw, 0.0f));
		// Creeps toward the crew member with a slow sideways sway; a stalker moves much faster while unseen.
		const float Speed = StalkSpeed * (0.5f + Intensity) * (bStalker && !bWatched ? 3.2f : 1.0f);
		AddActorWorldOffset((ToViewer2D.GetSafeNormal() + StalkDir * 0.25f * FMath::Sin(Age * 0.7f)).GetClampedToMaxSize(1.0f) * Speed * DeltaTime);
		SetGlow(4.0f, 0.0f);
		if (bWatched && Distance < 1600.0f)
		{
			State = EState::Staring;
			StateTime = 0.0f;
			UnwatchedTime = 0.0f;
		}
		if (Distance < 260.0f && (bStalker || Intensity >= 0.55f))
		{
			// It reached you.
			State = EState::Lunging;
			StateTime = 0.0f;
		}
		else if (Distance < 220.0f || Age > Lifetime)
		{
			State = EState::Vanishing;
			StateTime = 0.0f;
		}
		break;
	}

	case EState::Staring:
		// Frozen, eyes flaring - daring you to pull the trigger.
		SetActorRotation(FRotator(0.0f, ToViewer2D.Rotation().Yaw, 0.0f));
		SetGlow(6.0f + 10.0f * FMath::Clamp(StateTime / StareBeforeLungeSeconds, 0.0f, 1.0f), 0.0f);
		// Look away and it is closer when you look back.
		UnwatchedTime = bWatched ? 0.0f : UnwatchedTime + DeltaTime;
		if (bStalker && UnwatchedTime > 0.5f)
		{
			AddActorWorldOffset(ToViewer2D.GetSafeNormal() * FMath::Min(170.0f, FMath::Max(ToViewer2D.Size() - 250.0f, 0.0f)));
			State = EState::Stalking;
			StateTime = 0.0f;
			if (const AMarsCharacter* C = Cast<AMarsCharacter>(V))
			{
				if (UMarsAudioManager* Audio = C->GetAudioManager())
				{
					Audio->PlayWetClicks(GetActorLocation());
				}
			}
			break;
		}
		if (StateTime > StareBeforeLungeSeconds * (bStalker ? 1.6f : 1.0f))
		{
			State = EState::Lunging;
			StateTime = 0.0f;
			if (const AMarsCharacter* C = Cast<AMarsCharacter>(V))
			{
				if (UMarsAudioManager* Audio = C->GetAudioManager())
				{
					Audio->PlayPhantomShriek(GetActorLocation());
				}
			}
		}
		break;

	case EState::Lunging:
		AddActorWorldOffset(ToViewer2D.GetSafeNormal() * LungeSpeed * DeltaTime);
		SetGlow(18.0f, 0.0f);
		if (ToViewer2D.Size() < 140.0f || StateTime > 1.5f)
		{
			if (AMarsCharacter* C = Cast<AMarsCharacter>(V))
			{
				if (UPlayerBiometricsComponent* Bio = C->GetBiometrics())
				{
					// It was never there - but the neglected body believes it.
					if (bStalker || Intensity >= 0.55f || Bio->GetNeglect01() >= 0.4f)
					{
						Strike();
					}
					else
					{
						Bio->NotifyStartle(0.9f);
					}
				}
			}
			Destroy(); // it was never there
			return;
		}
		break;

	case EState::Peeking:
	{
		// Leans out from behind the jamb, watching; gone the instant you look straight at it or light it.
		SetActorRotation(FRotator(0.0f, ToViewer2D.Rotation().Yaw, 0.0f));
		const float Lean = FMath::Clamp(StateTime / 1.5f, 0.0f, 1.0f) * (28.0f + 6.0f * FMath::Sin(Age * 1.3f));
		SetActorLocation(PeekBase + LeanDir * Lean);
		SetGlow(4.0f + 3.0f * FMath::Sin(Age * 5.0f), 0.0f);
		bool bLit = false;
		if (const AMarsCharacter* C = Cast<AMarsCharacter>(V))
		{
			bLit = C->IsLampOn() && IsViewerLookingDirectly(0.9f);
		}
		if (IsViewerLookingDirectly(0.975f) || bLit || Distance < 350.0f)
		{
			State = EState::Scuttling;
			StateTime = 0.0f;
			if (AMarsCharacter* C = Cast<AMarsCharacter>(V))
			{
				if (UMarsAudioManager* Audio = C->GetAudioManager())
				{
					Audio->PlayWetClicks(GetActorLocation());
				}
			}
		}
		else if (Age > Lifetime)
		{
			State = EState::Vanishing;
			StateTime = 0.0f;
		}
		break;
	}

	case EState::Vanishing:
		SetActorScale3D(FVector(1.0f, FMath::Max(1.0f - StateTime * 4.0f, 0.02f), 1.0f));
		if (StateTime > 0.25f)
		{
			Destroy();
			return;
		}
		break;

	case EState::Collapsing:
	{
		// 0.0-0.75 s: convulses - the body jerks and tears against itself, eyes strobing, flickering like bad
		// video. 0.75-1.25 s: topples. 1.25-2.4 s: crumbles into black ash and white static.
		const float ConvulseEnd = 0.75f;
		if (StateTime < ConvulseEnd)
		{
			if (BodyPivot)
			{
				BodyPivot->SetRelativeRotation(FRotator(FMath::FRandRange(-28.0f, 18.0f), FMath::FRandRange(-25.0f, 25.0f), FMath::FRandRange(-30.0f, 30.0f)));
				BodyPivot->SetRelativeLocation(FVector(FMath::FRandRange(-7.0f, 7.0f), FMath::FRandRange(-7.0f, 7.0f), FMath::FRandRange(-4.0f, 9.0f)));
			}
			for (int32 i = 0; i < TwitchParts.Num(); ++i)
			{
				if (TwitchParts[i] && TwitchBase.IsValidIndex(i))
				{
					TwitchParts[i]->SetRelativeRotation(TwitchBase[i] + FRotator(FMath::FRandRange(-60.0f, 60.0f), FMath::FRandRange(-50.0f, 50.0f), 0.0f));
				}
			}
			if (HeadPivot) { HeadPivot->SetRelativeRotation(FRotator(FMath::FRandRange(-40.0f, 40.0f), FMath::FRandRange(-60.0f, 60.0f), FMath::FRandRange(-50.0f, 50.0f))); }
			if (ArmL) { ArmL->SetRelativeRotation(FRotator(FMath::FRandRange(-90.0f, 40.0f), 0, FMath::FRandRange(-40.0f, 10.0f))); }
			if (ArmR) { ArmR->SetRelativeRotation(FRotator(FMath::FRandRange(-90.0f, 40.0f), 0, FMath::FRandRange(-10.0f, 40.0f))); }
			SetGlow(FMath::RandBool() ? 30.0f : 0.0f, 0.0f);
			// Static flicker: limbs blink in and out of existence.
			for (UStaticMeshComponent* P : BodyParts)
			{
				if (P) { P->SetVisibility(FMath::FRand() > 0.18f); }
			}
			break;
		}
		if (!bAshSpawned)
		{
			bAshSpawned = true;
			for (UStaticMeshComponent* P : BodyParts)
			{
				if (P) { P->SetVisibility(true); }
			}
			SpawnAsh();
		}
		const float T2 = StateTime - ConvulseEnd;
		const float Fall = FMath::Clamp(T2 / 0.5f, 0.0f, 1.0f);
		if (BodyPivot)
		{
			BodyPivot->SetRelativeLocation(FVector::ZeroVector);
			BodyPivot->SetRelativeRotation(FRotator(-88.0f * FMath::Square(Fall), 0.0f, 12.0f * Fall));
			const float Shrink = FMath::Clamp(1.0f - (T2 - 0.5f) / 1.0f, 0.0f, 1.0f);
			BodyPivot->SetRelativeScale3D(FVector(Shrink > 0.0f ? 1.0f : 0.01f, Shrink, FMath::Max(Shrink, 0.01f)));
		}
		SetGlow(FMath::Max(8.0f * (1.0f - T2), 0.0f), 0.0f);
		for (int32 i = 0; i < AshParts.Num(); ++i)
		{
			if (UStaticMeshComponent* Ash = AshParts[i])
			{
				AshVelocity[i].Z -= 160.0f * DeltaTime;
				Ash->AddRelativeLocation(AshVelocity[i] * DeltaTime);
				Ash->SetRelativeScale3D(Ash->GetRelativeScale3D() * FMath::Max(1.0f - DeltaTime * 1.1f, 0.0f));
			}
		}
		if (StateTime > 2.4f)
		{
			Destroy();
			return;
		}
		break;
	}
	}
}
