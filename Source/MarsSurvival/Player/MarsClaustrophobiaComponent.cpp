#include "Player/MarsClaustrophobiaComponent.h"

#include "MarsSurvival.h"
#include "Core/MarsDirector.h"
#include "Core/MarsHints.h"
#include "Core/MarsUserSettings.h"
#include "Player/MarsCharacter.h"
#include "Player/PlayerBiometricsComponent.h"
#include "Vehicles/MarsTrackedRover.h"
#include "World/MarsWreck.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"

UMarsClaustrophobiaComponent::UMarsClaustrophobiaComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

float UMarsClaustrophobiaComponent::Probe(const AMarsCharacter* C) const
{
	// The rover cab: a steel box you are strapped into. The chase view is still you in there, only less so.
	if (const AMarsTrackedRover* Rover = Cast<AMarsTrackedRover>(C->GetAttachParentActor()))
	{
		return Rover->IsCockpitView() ? 0.4f : 0.15f;
	}
	UWorld* World = GetWorld();
	const UCameraComponent* Cam = C->GetFirstPersonCamera();
	const FVector Eye = Cam ? Cam->GetComponentLocation() : C->GetActorLocation() + FVector(0.0f, 0.0f, 60.0f);
	FCollisionQueryParams Q(SCENE_QUERY_STAT(MarsClaustrophobia), false, C);

	// Eight directions at eye level: the narrowest span across you, and how much of the ring is close.
	const float Reach = 350.0f;
	float D[8];
	int32 Close = 0;
	for (int32 i = 0; i < 8; ++i)
	{
		const float A = i * PI / 4.0f;
		FHitResult Hit;
		D[i] = World->LineTraceSingleByChannel(Hit, Eye, Eye + FVector(FMath::Cos(A), FMath::Sin(A), 0.0f) * Reach, ECC_Visibility, Q) ? Hit.Distance : Reach;
		Close += D[i] < 200.0f ? 1 : 0;
	}
	float Width = Reach * 2.0f;
	for (int32 i = 0; i < 4; ++i)
	{
		Width = FMath::Min(Width, D[i] + D[i + 4]);
	}
	FHitResult Up;
	const float Head = World->LineTraceSingleByChannel(Up, Eye, Eye + FVector(0.0f, 0.0f, 300.0f), ECC_Visibility, Q) ? Up.Distance : 300.0f;

	// A 2.4 m passage starts to press in; 70 cm is a squeeze. A ceiling within 80 cm of your eyes, the same.
	const float TightW = FMath::Clamp((240.0f - Width) / 170.0f, 0.0f, 1.0f);
	const float TightH = FMath::Clamp((80.0f - Head) / 60.0f, 0.0f, 1.0f);
	float Tight = FMath::Max(TightW, TightH) * (0.55f + 0.45f * Close / 8.0f);
	if (TightW > 0.3f && TightH > 0.3f)
	{
		Tight = FMath::Min(Tight + 0.2f, 1.0f); // walls AND a low roof: a duct
	}
	if (const AMarsWreck* Wreck = AMarsWreck::FindWreckAt(C, C->GetActorLocation()))
	{
		Tight = FMath::Max(Tight, Wreck->GetCrampedness(C->GetActorLocation()) * 0.8f);
	}
	return Tight;
}

void UMarsClaustrophobiaComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	AMarsCharacter* C = Cast<AMarsCharacter>(GetOwner());
	if (!C)
	{
		return;
	}
	UPlayerBiometricsComponent* Bio = C->GetBiometrics();
	const bool bAwake = Bio && !Bio->IsDead() && !C->IsSleeping();

	ProbeTimer -= DeltaTime;
	if (ProbeTimer <= 0.0f)
	{
		ProbeTimer = 0.2f;
		ProbeTarget = bAwake ? Probe(C) : 0.0f;
	}
	Cramped = FMath::FInterpTo(Cramped, ProbeTarget, DeltaTime, ProbeTarget > Cramped ? 1.2f : 0.8f);

	// Holding still steadies the breathing; a long squeeze winds you up.
	StillTime = C->GetVelocity().Size2D() < 15.0f ? StillTime + DeltaTime : 0.0f;
	bSteadying = Cramped > 0.3f && StillTime > 1.5f;
	SqueezeTime = Cramped > 0.45f ? SqueezeTime + DeltaTime : FMath::Max(SqueezeTime - DeltaTime * 2.0f, 0.0f);

	// How much the squeeze gets to you: panic, illness and the base's own tension make it worse.
	const float Panic = Bio ? Bio->PanicLevel : 0.0f;
	const float Stage = Bio ? Bio->GetStageIndex() / 4.0f : 0.0f;
	const UMarsDirector* Base = UMarsDirector::Get(this);
	const float Susceptibility = FMath::Clamp(0.35f + 0.45f * Panic + 0.2f * Stage + 0.3f * (Base ? Base->GetTension01() : 0.0f), 0.0f, 1.0f);
	float Target = bAwake ? Cramped * Susceptibility + FMath::Clamp(SqueezeTime / 45.0f, 0.0f, 1.0f) * 0.25f * Cramped : 0.0f;
	if (bSteadying)
	{
		Target *= 0.4f;
	}
	Target = FMath::Clamp(Target, 0.0f, 1.0f);
	Dread = FMath::FInterpTo(Dread, Target, DeltaTime, Target > Dread ? 0.7f : 0.45f);

	if (bAwake)
	{
		if (Dread > 0.45f && !bSteadying && Bio->PanicLevel < 0.6f)
		{
			Bio->PanicLevel = FMath::Min(Bio->PanicLevel + DeltaTime * 0.03f * Dread, 0.6f);
		}
		else if (bSteadying && Bio->PanicLevel > 0.05f)
		{
			Bio->AdministerSedative(DeltaTime * 0.02f);
		}
		// The first real squeeze: A.R.I.A. teaches the breathing.
		HintTime = Dread > 0.45f ? HintTime + DeltaTime : 0.0f;
		if (HintTime > 3.0f)
		{
			MarsHints::Trigger(this, TEXT("TightSpace"));
		}
	}

	// Narrowed view, on top of the player's own field-of-view setting (only while looking through your own eyes).
	const float PanicSpike = FMath::Clamp((Panic - 0.5f) / 0.5f, 0.0f, 1.0f);
	FovNarrow = FMath::FInterpTo(FovNarrow, 10.0f * Dread + 4.0f * PanicSpike * Cramped, DeltaTime, 2.0f);
	if (UCameraComponent* Cam = C->GetFirstPersonCamera())
	{
		const float Want = FMarsUserSettings::Get().FieldOfView - FovNarrow;
		if (FMath::Abs(Cam->FieldOfView - Want) > 0.05f)
		{
			Cam->SetFieldOfView(Want);
		}
	}
}
