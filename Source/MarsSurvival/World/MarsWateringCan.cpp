#include "World/MarsWateringCan.h"

#include "Player/MarsCharacter.h"
#include "Props/MarsPropBuilder.h"
#include "Camera/CameraComponent.h"
#include "Components/SceneComponent.h"
#include "EngineUtils.h"

namespace
{
	/** A straight cylinder from A to B (prop parts are centred, axis Z). */
	void CanRod(USceneComponent* Parent, const FVector& A, const FVector& B, float Diameter, const FLinearColor& Color)
	{
		const FVector Mid = (A + B) * 0.5f;
		AMarsPropBuilder::AddPart(Parent, EMarsPropShape::Cylinder, Mid, FVector(Diameter, Diameter, (B - A).Size() + Diameter * 0.3f),
			FRotationMatrix::MakeFromZ(B - A).Rotator(), Color, 0.0f, false, TEXT("NoDetail"));
	}
}

AMarsWateringCan::AMarsWateringCan()
{
	PrimaryActorTick.bCanEverTick = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
}

void AMarsWateringCan::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	using S = EMarsPropShape;
	// The pivot sits at the top handle, so tilting pours from the spout the way a hand would.
	Body = AMarsPropBuilder::AddPivot(Root, FVector(0, 0, 0), FRotator::ZeroRotator, NAME_None);
	USceneComponent* B = Body;
	auto P = [B](S Shape, const FVector& L, const FVector& Sz, const FRotator& R, const FLinearColor& C, float E = 0.0f)
	{
		return AMarsPropBuilder::AddPart(B, Shape, L, Sz, R, C, E, false, TEXT("NoDetail"));
	};
	const FLinearColor CanEnamel(0.14f, 0.4f, 0.2f);
	const FLinearColor CanEnamelDark(0.09f, 0.28f, 0.14f);
	const FLinearColor CanBrass(0.85f, 0.6f, 0.18f);
	const FLinearColor CanRubber(0.05f, 0.05f, 0.055f);
	const FLinearColor CanHoles(0.04f, 0.03f, 0.02f);

	// Tank: rubber foot ring, enamelled body with two rolled seams, domed shoulder.
	P(S::Cylinder, FVector(0, 0, 0.8f), FVector(21.0f, 21.0f, 1.6f), FRotator::ZeroRotator, CanRubber);
	P(S::Cylinder, FVector(0, 0, 13.0f), FVector(20.0f, 20.0f, 23.0f), FRotator::ZeroRotator, CanEnamel);
	for (const float Z : { 5.0f, 21.0f })
	{
		P(S::Cylinder, FVector(0, 0, Z), FVector(20.7f, 20.7f, 0.9f), FRotator::ZeroRotator, CanEnamelDark);
	}
	P(S::Sphere, FVector(0, 0, 24.5f), FVector(20.0f, 20.0f, 7.5f), FRotator::ZeroRotator, CanEnamel);
	// Fill neck with a rolled rim and dark water inside.
	P(S::Cylinder, FVector(-3.0f, 0, 28.0f), FVector(8.0f, 8.0f, 4.0f), FRotator::ZeroRotator, CanEnamel);
	P(S::Cylinder, FVector(-3.0f, 0, 30.2f), FVector(9.2f, 9.2f, 0.9f), FRotator::ZeroRotator, CanEnamelDark);
	P(S::Cylinder, FVector(-3.0f, 0, 30.5f), FVector(7.0f, 7.0f, 0.3f), FRotator::ZeroRotator, FLinearColor(0.05f, 0.12f, 0.2f));
	// Level window and a label plate.
	P(S::Box, FVector(0, -10.1f, 13.0f), FVector(3.0f, 0.6f, 16.0f), FRotator::ZeroRotator, FLinearColor(0.35f, 0.6f, 0.9f, 0.55f));
	P(S::Box, FVector(0, 10.15f, 15.0f), FVector(8.0f, 0.5f, 4.5f), FRotator::ZeroRotator, FLinearColor(0.92f, 0.92f, 0.88f));
	P(S::Box, FVector(0, 10.45f, 16.2f), FVector(6.0f, 0.3f, 0.8f), FRotator::ZeroRotator, FLinearColor(0.08f, 0.35f, 0.15f));
	P(S::Box, FVector(0, 10.45f, 14.4f), FVector(4.0f, 0.3f, 0.6f), FRotator::ZeroRotator, FLinearColor(0.15f, 0.15f, 0.16f));

	// Spout: from low on the front of the tank, tapering up past the shoulder, braced to the body.
	const FVector SpoutA(8.0f, 0, 6.0f);
	const FVector SpoutB(34.0f, 0, 30.0f);
	const FVector Dir = (SpoutB - SpoutA).GetSafeNormal();
	const float SpoutLen = (SpoutB - SpoutA).Size();
	for (int32 i = 0; i < 3; ++i)
	{
		CanRod(B, SpoutA + Dir * (SpoutLen * i / 3.0f), SpoutA + Dir * (SpoutLen * (i + 1) / 3.0f), 3.4f - i * 0.6f, CanEnamel);
	}
	CanRod(B, FVector(9.5f, 0, 20.0f), SpoutA + Dir * SpoutLen * 0.55f, 1.0f, CanEnamelDark);                       // brace
	// CanBrass rose: a flared collar and a perforated face.
	const FVector RoseAt = SpoutB + Dir * 1.5f;
	const FRotator RoseRot = FRotationMatrix::MakeFromZ(Dir).Rotator();
	P(S::Cylinder, RoseAt, FVector(3.4f, 3.4f, 2.4f), RoseRot, CanBrass);
	P(S::Cylinder, RoseAt + Dir * 1.6f, FVector(6.6f, 6.6f, 1.2f), RoseRot, CanBrass);
	FVector Ax, Ay;
	Dir.FindBestAxisVectors(Ax, Ay);
	const FVector Face = RoseAt + Dir * 2.25f;
	P(S::Sphere, Face, FVector(0.5f, 0.5f, 0.3f), RoseRot, CanHoles);
	for (int32 Ring = 1; Ring <= 2; ++Ring)
	{
		const int32 Count = Ring * 6;
		for (int32 k = 0; k < Count; ++k)
		{
			const float A = 2.0f * PI * k / Count + Ring * 0.3f;
			P(S::Sphere, Face + (Ax * FMath::Cos(A) + Ay * FMath::Sin(A)) * (Ring * 1.3f), FVector(0.45f, 0.45f, 0.3f), RoseRot, CanHoles);
		}
	}

	// Top carry handle: an arc over the shoulder with a rubber grip; rear handle down the back.
	const int32 ArcSeg = 6;
	FVector Prev;
	for (int32 i = 0; i <= ArcSeg; ++i)
	{
		const float T = static_cast<float>(i) / ArcSeg;
		const FVector Pt(FMath::Lerp(-8.5f, 8.5f, T), 0, 27.0f + 12.0f * FMath::Sin(T * PI));
		if (i > 0)
		{
			CanRod(B, Prev, Pt, 2.0f, (i == 3 || i == 4) ? CanRubber : CanEnamel);
		}
		Prev = Pt;
	}
	const FVector RearPts[4] = { FVector(-10.0f, 0, 22.0f), FVector(-15.5f, 0, 19.0f), FVector(-16.0f, 0, 11.0f), FVector(-10.0f, 0, 6.0f) };
	for (int32 i = 0; i < 3; ++i)
	{
		CanRod(B, RearPts[i], RearPts[i + 1], 2.0f, i == 1 ? CanRubber : CanEnamel);
	}
	for (const FVector& Rivet : { FVector(-8.6f, 0, 27.2f), FVector(8.6f, 0, 27.2f), RearPts[0], RearPts[3] })
	{
		P(S::Sphere, Rivet + FVector(0, 1.1f, 0), FVector(0.9f, 0.9f, 0.9f), FRotator::ZeroRotator, FLinearColor(0.55f, 0.56f, 0.58f));
		P(S::Sphere, Rivet - FVector(0, 1.1f, 0), FVector(0.9f, 0.9f, 0.9f), FRotator::ZeroRotator, FLinearColor(0.55f, 0.56f, 0.58f));
	}
}

void AMarsWateringCan::TakeInHand(AMarsCharacter* Crew)
{
	if (!Crew || !Crew->FirstPersonCamera || bInHand)
	{
		return;
	}
	RestTransform = GetActorTransform();
	bInHand = true;
	AttachToComponent(Crew->FirstPersonCamera, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	// Right hand on the top handle at arm's length, spout forward and a little left, as if about to pour onto
	// the tray in front of you. The origin is the can's foot, so the hand (handle top, ~31 cm up at this
	// scale) sits a hand's width below eye level. Held slightly smaller than life so it frames the lower right
	// instead of filling it.
	SetActorRelativeLocation(FVector(52.0f, 28.0f, -41.0f));
	SetActorRelativeRotation(FRotator(0.0f, -32.0f, 0.0f));
	SetActorRelativeScale3D(FVector(0.8f));
	SetPourTilt(0.0f);
}

void AMarsWateringCan::SetPourTilt(float Tilt01)
{
	if (Body)
	{
		Body->SetRelativeRotation(FRotator(-55.0f * FMath::Clamp(Tilt01, 0.0f, 1.0f), 0.0f, 0.0f));
	}
}

void AMarsWateringCan::PutBack()
{
	if (!bInHand)
	{
		return;
	}
	bInHand = false;
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	SetActorTransform(RestTransform);
	SetPourTilt(0.0f);
}

AMarsWateringCan* AMarsWateringCan::FindNear(const AActor* Origin, float Radius)
{
	if (!Origin || !Origin->GetWorld())
	{
		return nullptr;
	}
	AMarsWateringCan* Best = nullptr;
	float BestD = Radius * Radius;
	for (TActorIterator<AMarsWateringCan> It(Origin->GetWorld()); It; ++It)
	{
		const float D = FVector::DistSquared(It->bInHand ? It->RestTransform.GetLocation() : It->GetActorLocation(), Origin->GetActorLocation());
		if (D < BestD)
		{
			BestD = D;
			Best = *It;
		}
	}
	return Best;
}
