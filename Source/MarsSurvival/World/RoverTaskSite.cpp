#include "World/RoverTaskSite.h"

#include "AI/AriaSubsystem.h"
#include "Core/MarsNarrativeDirector.h"
#include "Player/MarsCharacter.h"
#include "Player/PlayerBiometricsComponent.h"
#include "Props/MarsPropBuilder.h"
#include "Vehicles/MarsTrackedRover.h"
#include "Items/MarsItemLibrary.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"

ARoverTaskSite::ARoverTaskSite()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.1f;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	Beacon = CreateDefaultSubobject<UPointLightComponent>(TEXT("Beacon"));
	Beacon->SetupAttachment(GetRootComponent());
	Beacon->SetRelativeLocation(FVector(0, 0, 420.0f));
	Beacon->SetIntensityUnits(ELightUnits::Lumens);
	Beacon->SetIntensity(1800.0f);
	Beacon->SetAttenuationRadius(1600.0f);
	Beacon->SetCastShadows(false);
}

void ARoverTaskSite::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	Build();
}

void ARoverTaskSite::Build()
{
	using S = EMarsPropShape;
	USceneComponent* Root = GetRootComponent();
	StatusParts.Reset();
	const FLinearColor SiteOrange(0.95f, 0.42f, 0.08f);
	const FLinearColor White(0.85f, 0.86f, 0.88f);
	const FLinearColor Dark(0.08f, 0.08f, 0.09f);
	const FLinearColor Steel(0.42f, 0.43f, 0.45f);
	auto Part = [&](S Shape, const FVector& L, const FVector& Sz, const FRotator& R, const FLinearColor& C, float E = 0.0f, bool bCol = false)
	{
		return AMarsPropBuilder::AddPart(Root, Shape, L, Sz, R, C, E, bCol);
	};

	// Ring of survey stakes with orange flags around the work area (radius 9 m).
	for (int32 i = 0; i < 10; ++i)
	{
		const float A = i * 2.0f * PI / 10.0f;
		const FVector P(FMath::Cos(A) * 900.0f, FMath::Sin(A) * 900.0f, 0.0f);
		Part(S::Cylinder, P + FVector(0, 0, 70), FVector(5, 5, 140), FRotator::ZeroRotator, White);
		Part(S::Box, P + FVector(0, 14, 128), FVector(2, 28, 18), FRotator::ZeroRotator, SiteOrange, 1.5f);
	}

	switch (Task)
	{
	case ERoverTask::Calibrate:
		// Two gate pylons with a laser-target plate on each.
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			Part(S::Box, FVector(0, Side * 420.0f, 150), FVector(40, 40, 300), FRotator::ZeroRotator, White, 0.0f, true);
			Part(S::Box, FVector(0, Side * 420.0f, 240), FVector(44, 44, 60), FRotator::ZeroRotator, SiteOrange, 2.0f);
			if (UStaticMeshComponent* L = Part(S::Sphere, FVector(0, Side * 420.0f, 315), FVector(28, 28, 28), FRotator::ZeroRotator, FLinearColor(1.0f, 0.6f, 0.1f), 10.0f))
			{
				StatusParts.Add(L);
			}
		}
		break;
	case ERoverTask::DeploySensor:
		// Bore-hole collar on a cleared pad, a tripod and a cable reel waiting for the seismometer.
		Part(S::Cylinder, FVector(0, 0, 3), FVector(500, 500, 6), FRotator::ZeroRotator, FLinearColor(0.3f, 0.14f, 0.07f));
		Part(S::Cylinder, FVector(0, 0, 12), FVector(60, 60, 20), FRotator::ZeroRotator, Steel);
		for (int32 k = 0; k < 3; ++k)
		{
			const float A = k * 2.0f * PI / 3.0f;
			Part(S::Cylinder, FVector(FMath::Cos(A) * 45.0f, FMath::Sin(A) * 45.0f, 80), FVector(5, 5, 170), FRotator(FMath::Sin(A) * 15.0f, 0, -FMath::Cos(A) * 15.0f), Steel);
		}
		Part(S::Cylinder, FVector(140, 0, 30), FVector(50, 50, 40), FRotator(90, 0, 0), SiteOrange);
		if (UStaticMeshComponent* L = Part(S::Sphere, FVector(0, 0, 175), FVector(18, 18, 18), FRotator::ZeroRotator, FLinearColor(1.0f, 0.6f, 0.1f), 10.0f))
		{
			StatusParts.Add(L);
		}
		break;
	case ERoverTask::Drill:
		// Checkered hazard pad marking the drill target + a core-marker mast.
		for (int32 x = -2; x <= 2; ++x)
		{
			for (int32 y = -2; y <= 2; ++y)
			{
				Part(S::Box, FVector(x * 110.0f, y * 110.0f, 3), FVector(108, 108, 6), FRotator::ZeroRotator, ((x + y) & 1) ? SiteOrange : White);
			}
		}
		Part(S::Cylinder, FVector(0, 0, 8), FVector(70, 70, 10), FRotator::ZeroRotator, Dark);
		Part(S::Cylinder, FVector(330, 0, 200), FVector(8, 8, 400), FRotator::ZeroRotator, White);
		if (UStaticMeshComponent* L = Part(S::Sphere, FVector(330, 0, 405), FVector(26, 26, 26), FRotator::ZeroRotator, FLinearColor(1.0f, 0.6f, 0.1f), 10.0f))
		{
			StatusParts.Add(L);
		}
		break;
	case ERoverTask::Salvage:
		// Torn cargo container half buried in the regolith.
		Part(S::Box, FVector(0, 0, 70), FVector(320, 160, 150), FRotator(8, 20, -6), FLinearColor(0.55f, 0.56f, 0.6f), 0.0f, true);
		Part(S::Box, FVector(30, 0, 150), FVector(300, 150, 10), FRotator(8, 20, -6), Dark);
		Part(S::Box, FVector(-140, 40, 30), FVector(80, 60, 60), FRotator(30, 60, 12), SiteOrange);
		if (UStaticMeshComponent* L = Part(S::Sphere, FVector(0, 0, 200), FVector(20, 20, 20), FRotator::ZeroRotator, FLinearColor(1.0f, 0.6f, 0.1f), 10.0f))
		{
			StatusParts.Add(L);
		}
		break;
	}
	SetStatus(bCompleted);
}

void ARoverTaskSite::SetStatus(bool bDone)
{
	const FLinearColor C = bDone ? FLinearColor(0.2f, 1.0f, 0.35f) : FLinearColor(1.0f, 0.55f, 0.1f);
	for (UStaticMeshComponent* P : StatusParts)
	{
		if (UMaterialInstanceDynamic* MID = P ? Cast<UMaterialInstanceDynamic>(P->GetMaterial(0)) : nullptr)
		{
			MID->SetVectorParameterValue(TEXT("EmissiveColor"), C * 10.0f);
		}
	}
	if (Beacon)
	{
		Beacon->SetLightColor(C);
	}
}

float ARoverTaskSite::GetToolSeconds() const
{
	switch (Task)
	{
	case ERoverTask::Drill: return 9.0f;
	case ERoverTask::DeploySensor: return 6.0f;
	case ERoverTask::Salvage: return 7.0f;
	default: return 0.0f;
	}
}

FString ARoverTaskSite::GetVerb() const
{
	switch (Task)
	{
	case ERoverTask::Drill: return TEXT("DRILL CORE");
	case ERoverTask::DeploySensor: return TEXT("DEPLOY SEISMOMETER");
	case ERoverTask::Salvage: return TEXT("SALVAGE CLAW");
	default: return TEXT("CALIBRATION GATE");
	}
}

void ARoverTaskSite::Complete(AMarsTrackedRover* Rover)
{
	if (bCompleted)
	{
		return;
	}
	bCompleted = true;
	SetStatus(true);
	AMarsCharacter* Driver = Rover ? Rover->GetDriver() : nullptr;
	if (Rover && YieldItem != EMarsItemType::None && YieldCount > 0)
	{
		Rover->AddCargo(YieldItem, YieldCount);
	}
	if (Driver)
	{
		FString Msg = FString::Printf(TEXT("%s - %s COMPLETE"), *SiteLabel, *GetVerb());
		if (YieldItem != EMarsItemType::None)
		{
			Msg += FString::Printf(TEXT("  (+%d %s to the sample store)"), YieldCount, *UMarsItemLibrary::GetItemName(YieldItem).ToString().ToUpper());
		}
		Driver->ShowNotification(FText::FromString(Msg), 4.0f);
		if (BioExposure > 0.0f)
		{
			if (UPlayerBiometricsComponent* Bio = Driver->GetBiometrics())
			{
				Bio->ExtremophileBioLoad = FMath::Min(Bio->ExtremophileBioLoad + BioExposure, 1.0f);
			}
		}
	}
	if (!CompletionLine.IsEmpty())
	{
		if (UAriaSubsystem* Aria = GetWorld()->GetSubsystem<UAriaSubsystem>())
		{
			Aria->SayScripted(CompletionLine);
		}
	}
	if (StoryEvent != NAME_None)
	{
		UMarsNarrativeDirector::Report(this, StoryEvent);
	}
}

void ARoverTaskSite::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	Time += DeltaTime;
	if (Beacon)
	{
		// Slow pulse while pending, steady green once done.
		Beacon->SetIntensity(bCompleted ? 900.0f : 1200.0f + 1100.0f * FMath::Max(FMath::Sin(Time * 3.0f), 0.0f));
	}
	// After loading a save: anything the story already saw done shows as done.
	SyncTimer -= DeltaTime;
	if (!bCompleted && SyncTimer <= 0.0f)
	{
		SyncTimer = 1.0f;
		if (const UMarsNarrativeDirector* Story = UMarsNarrativeDirector::Get(this))
		{
			if (StoryEvent != NAME_None && Story->GetFiredEvents().Contains(StoryEvent))
			{
				bCompleted = true;
				SetStatus(true);
			}
		}
	}
}
