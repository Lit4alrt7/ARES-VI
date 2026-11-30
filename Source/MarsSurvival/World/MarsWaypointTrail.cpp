#include "World/MarsWaypointTrail.h"

#include "Core/MarsNarrativeDirector.h"
#include "World/MarsStationSubsystem.h"
#include "Player/MarsCharacter.h"
#include "Props/MarsPropBuilder.h"
#include "Vehicles/MarsTrackedRover.h"
#include "World/SurfaceBeacon.h"
#include "EngineUtils.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"

AMarsWaypointTrail::AMarsWaypointTrail()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void AMarsWaypointTrail::BeginPlay()
{
	Super::BeginPlay();
	const FLinearColor Holo(0.25f, 0.85f, 1.0f, 0.75f);
	for (int32 i = 0; i < NumChevrons; ++i)
	{
		USceneComponent* Pivot = AMarsPropBuilder::AddPivot(GetRootComponent(), FVector::ZeroVector, FRotator::ZeroRotator, NAME_None);
		if (!Pivot)
		{
			continue;
		}
		Pivot->SetUsingAbsoluteLocation(true);
		Pivot->SetUsingAbsoluteRotation(true);
		TArray<TObjectPtr<UStaticMeshComponent>> Parts;
		// ">" made of two thin glowing bars lying on the floor, pointing along +X.
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			if (UStaticMeshComponent* Bar = AMarsPropBuilder::AddPart(Pivot, EMarsPropShape::Box, FVector(-12.0f, Side * 14.0f, 1.0f), FVector(44.0f, 7.0f, 1.0f), FRotator(0.0f, -Side * 38.0f, 0.0f), Holo, 6.0f))
			{
				Bar->SetCastShadow(false);
				Parts.Add(Bar);
			}
		}
		Chevrons.Add(Pivot);
		ChevronParts.Add(Parts);
	}

	// World-space objective beacon: a 300 m cyan light pillar with a pulsing halo ring, visible across the crater.
	Pillar = AMarsPropBuilder::AddPivot(GetRootComponent(), FVector::ZeroVector, FRotator::ZeroRotator, NAME_None);
	if (Pillar)
	{
		Pillar->SetUsingAbsoluteLocation(true);
		const FLinearColor Beam(0.25f, 0.85f, 1.0f, 0.35f);
		PillarParts.Add(AMarsPropBuilder::AddPart(Pillar, EMarsPropShape::Cylinder, FVector(0, 0, 15000.0f), FVector(320.0f, 320.0f, 30000.0f), FRotator::ZeroRotator, Beam, 4.0f));
		PillarParts.Add(AMarsPropBuilder::AddPart(Pillar, EMarsPropShape::Cylinder, FVector(0, 0, 15000.0f), FVector(90.0f, 90.0f, 30000.0f), FRotator::ZeroRotator, FLinearColor(0.7f, 0.95f, 1.0f, 0.6f), 10.0f));
		PillarParts.Add(AMarsPropBuilder::AddPart(Pillar, EMarsPropShape::Cylinder, FVector(0, 0, 400.0f), FVector(2400.0f, 2400.0f, 40.0f), FRotator::ZeroRotator, FLinearColor(0.25f, 0.85f, 1.0f, 0.25f), 6.0f));
		for (UStaticMeshComponent* P : PillarParts)
		{
			if (P)
			{
				P->SetCastShadow(false);
			}
		}
		Pillar->SetVisibility(false, true);
	}
}

void AMarsWaypointTrail::BuildBeaconPillars()
{
	bBeaconPillarsBuilt = true;
	const FLinearColor Beam(1.0f, 0.55f, 0.15f, 0.3f);
	for (TActorIterator<ASurfaceBeacon> It(GetWorld()); It; ++It)
	{
		if (It->BeaconLabel.StartsWith(TEXT("BCN-")))
		{
			continue; // player-deployed breadcrumbs stay on the visor only
		}
		USceneComponent* Pivot = AMarsPropBuilder::AddPivot(GetRootComponent(), FVector::ZeroVector, FRotator::ZeroRotator, NAME_None);
		if (!Pivot)
		{
			continue;
		}
		Pivot->SetUsingAbsoluteLocation(true);
		Pivot->SetWorldLocation(It->GetActorLocation());
		if (UStaticMeshComponent* Beam1 = AMarsPropBuilder::AddPart(Pivot, EMarsPropShape::Cylinder, FVector(0, 0, 12000.0f), FVector(110.0f, 110.0f, 24000.0f), FRotator::ZeroRotator, Beam, 5.0f))
		{
			Beam1->SetCastShadow(false);
		}
		if (UStaticMeshComponent* Core = AMarsPropBuilder::AddPart(Pivot, EMarsPropShape::Cylinder, FVector(0, 0, 12000.0f), FVector(45.0f, 45.0f, 24000.0f), FRotator::ZeroRotator, FLinearColor(1.0f, 0.5f, 0.12f, 0.7f), 4.0f))
		{
			Core->SetCastShadow(false);
		}
		Pivot->SetVisibility(false, true);
		BeaconPillars.Add(Pivot);
		PillarBeacons.Add(*It);
	}
}

void AMarsWaypointTrail::UpdateBeaconPillars(const FVector& MainPillarAt, bool bMainVisible, bool bShowAll)
{
	const APawn* Viewer = UGameplayStatics::GetPlayerPawn(this, 0);
	for (int32 i = 0; i < BeaconPillars.Num(); ++i)
	{
		const AActor* Beacon = PillarBeacons.IsValidIndex(i) ? PillarBeacons[i].Get() : nullptr;
		const bool bUnderMain = bMainVisible && Beacon && FVector::Dist2D(Beacon->GetActorLocation(), MainPillarAt) < 4000.0f;
		// You are already there: a 240 m beam right beside you is just glare.
		const bool bTooClose = Beacon && Viewer && FVector::Dist2D(Beacon->GetActorLocation(), Viewer->GetActorLocation()) < 30000.0f;
		if (BeaconPillars[i])
		{
			BeaconPillars[i]->SetVisibility(bShowAll && Beacon && !bUnderMain && !bTooClose, true);
		}
	}
}

void AMarsWaypointTrail::UpdatePillar()
{
	if (!Pillar)
	{
		return;
	}
	if (!bBeaconPillarsBuilt)
	{
		BuildBeaconPillars();
	}
	const UMarsNarrativeDirector* Story = UMarsNarrativeDirector::Get(this);
	constexpr bool bOrbit = false;
	const AActor* Target = Story ? Story->GetObjectiveTarget() : nullptr;
	const APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
	const AMarsCharacter* Walker = Cast<AMarsCharacter>(Pawn);
	const bool bFlying = Cast<AMarsTrackedRover>(Pawn) != nullptr; // driving the rover
	const bool bPlayerOutside = !Walker || !Walker->GetCurrentModule();
	if (Target == Pawn)
	{
		Target = nullptr; // never plant the beam on the craft you are flying
	}
	// Only for targets out on the surface / in orbit (not inside the station).
	bool bTargetOutside = Target != nullptr;
	FVector PillarAt = Target ? Target->GetActorLocation() : FVector::ZeroVector;
	if (Target && !bOrbit)
	{
		if (const UMarsStationSubsystem* Station = GetWorld()->GetSubsystem<UMarsStationSubsystem>())
		{
			bTargetOutside = Station->FindModuleContainingPoint(Target->GetActorLocation() + FVector(0, 0, 50.0f)) == nullptr;
		}
		// Flying home to an objective inside the station: mark the HOME pad instead.
		if (!bTargetOutside && bFlying)
		{
			for (TActorIterator<ASurfaceBeacon> It(GetWorld()); It; ++It)
			{
				if (It->BeaconLabel == TEXT("HOME"))
				{
					PillarAt = It->GetActorLocation();
					bTargetOutside = true;
					break;
				}
			}
		}
	}
	// Within ~50 m the beam is just glare - the on-screen diamond takes over.
	const bool bTooClose = Pawn && FVector::Dist2D(Pawn->GetActorLocation(), PillarAt) < 5000.0f;
	const bool bShow = Target && bTargetOutside && bPlayerOutside && !bTooClose && Story && (Story->AreWaypointsEnabled() || bOrbit);
	Pillar->SetVisibility(bShow, true);
	UpdateBeaconPillars(PillarAt, bShow, !bOrbit && bPlayerOutside && Story && Story->AreWaypointsEnabled() && (bFlying || (Story->IsEvaAuthorized())));
	if (bShow)
	{
		Pillar->SetWorldLocation(PillarAt - FVector(0, 0, bOrbit ? 15000.0f : 0.0f));
		const float Pulse = 0.6f + 0.4f * FMath::Sin(Time * 2.5f);
		if (PillarParts.IsValidIndex(2) && PillarParts[2])
		{
			PillarParts[2]->SetRelativeScale3D(FVector(24.0f * (0.6f + 0.6f * FMath::Frac(Time * 0.5f)), 24.0f * (0.6f + 0.6f * FMath::Frac(Time * 0.5f)), 0.4f));
		}
		if (PillarParts.IsValidIndex(1) && PillarParts[1])
		{
			if (UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(PillarParts[1]->GetMaterial(0)))
			{
				MID->SetVectorParameterValue(TEXT("EmissiveColor"), FLinearColor(0.7f, 0.95f, 1.0f) * 10.0f * Pulse);
			}
		}
	}
}

void AMarsWaypointTrail::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	Time += DeltaTime;
	UpdatePillar();

	const UMarsNarrativeDirector* Story = UMarsNarrativeDirector::Get(this);
	const AMarsCharacter* Player = Cast<AMarsCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	const AActor* Target = Story ? Story->GetObjectiveTarget() : nullptr;
	const bool bShow = Story && Story->AreWaypointsEnabled() && Player && Target && !Player->IsDead() && !Player->IsSleeping();

	int32 Visible = 0;
	if (bShow)
	{
		const FVector Feet = Player->GetActorLocation() - FVector(0.0f, 0.0f, 88.0f);
		FVector ToTarget = Target->GetActorLocation() - Feet;
		ToTarget.Z = 0.0f;
		const float Dist = ToTarget.Size();
		const FVector Dir = ToTarget.GetSafeNormal();
		const float Yaw = Dir.Rotation().Yaw;

		FCollisionQueryParams Params(SCENE_QUERY_STAT(WaypointTrail), false, Player);
		Params.AddIgnoredActor(this);
		for (int32 i = 0; i < Chevrons.Num(); ++i)
		{
			const float Along = 140.0f + i * 130.0f;
			if (Along > Dist - 60.0f)
			{
				break;
			}
			const FVector Probe = Feet + Dir * Along + FVector(0.0f, 0.0f, 60.0f);
			// Stop at walls: the trail ends at the bulkhead / doorway.
			FHitResult Block;
			if (GetWorld()->LineTraceSingleByChannel(Block, Player->GetActorLocation(), Probe, ECC_Visibility, Params) && Block.GetActor() != Target)
			{
				break;
			}
			// Hug the floor.
			FHitResult Floor;
			float Z = Feet.Z;
			if (GetWorld()->LineTraceSingleByChannel(Floor, Probe, Probe - FVector(0.0f, 0.0f, 400.0f), ECC_Visibility, Params))
			{
				Z = Floor.ImpactPoint.Z;
			}
			Chevrons[i]->SetWorldLocationAndRotation(FVector(Probe.X, Probe.Y, Z + 1.5f), FRotator(0.0f, Yaw, 0.0f));
			Chevrons[i]->SetVisibility(true, true);

			// Pulse running toward the goal.
			const float Wave = 0.35f + 0.65f * FMath::Pow(FMath::Max(FMath::Sin(Time * 4.0f - i * 0.7f), 0.0f), 3.0f);
			for (UStaticMeshComponent* Bar : ChevronParts[i])
			{
				if (UMaterialInstanceDynamic* MID = Bar ? Cast<UMaterialInstanceDynamic>(Bar->GetMaterial(0)) : nullptr)
				{
					MID->SetVectorParameterValue(TEXT("EmissiveColor"), FLinearColor(0.25f, 0.85f, 1.0f) * 7.0f * Wave);
				}
			}
			++Visible;
		}
	}
	for (int32 i = Visible; i < Chevrons.Num(); ++i)
	{
		Chevrons[i]->SetVisibility(false, true);
	}
}
