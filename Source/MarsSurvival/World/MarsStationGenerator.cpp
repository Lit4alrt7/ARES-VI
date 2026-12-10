#include "World/MarsStationGenerator.h"

#include "MarsSurvival.h"
#include "Base/AirlockModule.h"
#include "Base/BioDomeModule.h"
#include "Base/CommRelayModule.h"
#include "Base/MarsBaseModule.h"
#include "Base/MedicalBayModule.h"
#include "Stations/MarsSaveTerminal.h"
#include "Stations/MarsStoryStations.h"
#include "Stations/MarsCctvBank.h"
#include "Stations/MarsPackagingUnit.h"
#include "Stations/MarsRecreationStations.h"
#include "World/MarsBulkheadDoor.h"
#include "World/MarsHydroponicPlanter.h"
#include "World/MarsWateringCan.h"
#include "World/MarsVentHatch.h"
#include "World/MarsLadder.h"
#include "World/MarsRoofAccess.h"
#include "World/MarsRoverService.h"
#include "World/MarsKeepsake.h"
#include "Stations/MarsUpperDeckStations.h"
#include "Stations/MarsStoryStations.h"
#include "Engine/PointLight.h"
#include "Components/PointLightComponent.h"
#include "Vehicles/MarsTrackedRover.h"
#include "Items/MarsItemTypes.h"
#include "Items/MarsPickup.h"
#include "Props/MarsPropBuilder.h"
#include "Stations/MarsStations.h"
#include "World/MarsShuttle.h"
#include "Components/TextRenderComponent.h"
#include "Engine/TextRenderActor.h"
#include "Engine/World.h"
#include "GameFramework/PlayerStart.h"

namespace
{
	constexpr float WallT = 20.0f; // module wall thickness

	FVector DirFromYaw(float Yaw)
	{
		return FRotator(0.0f, Yaw, 0.0f).Vector();
	}

	uint8 K(EMarsPropKind Kind) { return static_cast<uint8>(Kind); }
}

AMarsStationGenerator::AMarsStationGenerator()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void AMarsStationGenerator::Track(AActor* Actor)
{
	if (Actor)
	{
		GeneratedActors.Add(Actor);
#if WITH_EDITOR
		Actor->SetFolderPath(TEXT("AresStation"));
#endif
	}
}

void AMarsStationGenerator::ClearStation()
{
	for (AActor* Actor : GeneratedActors)
	{
		if (IsValid(Actor))
		{
			Actor->Destroy();
		}
	}
	GeneratedActors.Reset();
}

// ----------------------------------------------------------------------------
// Spawning helpers
// ----------------------------------------------------------------------------

AMarsBaseModule* AMarsStationGenerator::SpawnModule(const FPlan& P)
{
	const FTransform Xf(FRotator(0.0f, P.Yaw, 0.0f), P.Center);
	AMarsBaseModule* Module = GetWorld()->SpawnActorDeferred<AMarsBaseModule>(P.Class, Xf, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Module)
	{
		return nullptr;
	}
	Module->ModuleType = P.Type;
	switch (P.Type)
	{
	case EMarsModuleType::AirlockDecon:     Module->SectorColor = FLinearColor(1.0f, 0.55f, 0.12f); break; // amber hazard
	case EMarsModuleType::EvaPrep:          Module->SectorColor = FLinearColor(1.0f, 0.32f, 0.18f); break; // crimson
	case EMarsModuleType::AeroponicBioDome: Module->SectorColor = FLinearColor(0.15f, 1.0f, 0.7f); break;  // teal bioluminescence
	case EMarsModuleType::XenobiologyLab:   Module->SectorColor = FLinearColor(0.35f, 1.0f, 0.4f); break;  // emerald
	case EMarsModuleType::MedicalBay:       Module->SectorColor = FLinearColor(0.75f, 0.95f, 1.0f); break; // sterile cyan-white
	case EMarsModuleType::StorageCommRelay: Module->SectorColor = FLinearColor(0.9f, 0.25f, 1.0f); break;  // neon magenta
	case EMarsModuleType::CrewQuarters:     Module->SectorColor = FLinearColor(1.0f, 0.72f, 0.45f); break; // warm
	case EMarsModuleType::ObservationDeck:  Module->SectorColor = FLinearColor(0.55f, 0.75f, 1.0f); break;  // sky
	case EMarsModuleType::CrewLounge:       Module->SectorColor = FLinearColor(1.0f, 0.62f, 0.38f); break;  // lamplight
	case EMarsModuleType::AriaCore:         Module->SectorColor = FLinearColor(1.0f, 0.5f, 0.22f); break;   // her colour
	case EMarsModuleType::UpperBioDome:     Module->SectorColor = FLinearColor(0.5f, 1.0f, 0.55f); break;   // leaf
	case EMarsModuleType::Stairwell:        Module->SectorColor = FLinearColor(0.9f, 0.85f, 0.7f); break;   // plain
	default:                                Module->SectorColor = P.bDuct ? FLinearColor(1.0f, 0.4f, 0.1f) : FLinearColor(0.35f, 0.55f, 1.0f); break;
	}
	Module->RoomSize = P.Size;
	Module->bFrontDoorway = P.bFront;
	Module->bBackDoorway = P.bBack;
	Module->bLeftDoorway = P.bLeft;
	Module->bRightDoorway = P.bRight;
	Module->bLeftWindow = P.bLeftWindow;
	Module->LeftDoorwayOffset = P.LeftOffset;
	Module->RightDoorwayOffset = P.RightOffset;
	Module->DoorwaySize = P.DoorSize;
	Module->SideDoorwaySize = P.SideDoorSize;
	Module->SectorLabel = P.Label;
	Module->SignFrontText = P.FrontSign;
	Module->SignBackText = P.BackSign;
	Module->SignLeftText = P.LeftSign;
	Module->SignRightText = P.RightSign;
	Module->bFrontWindow = P.bFrontWindow;
	Module->bCeilingOpening = P.bCeilingOpening;
	Module->CeilingOpeningRect = P.CeilingOpening;
	Module->bFloorOpening = P.bFloorOpening;
	Module->FloorOpeningRect = P.FloorOpening;
	Module->bGlassCeiling = P.bGlassCeiling;
	Module->RightDoorwaySize = P.RightDoorSize;
	Module->FrontDoorwaySize = P.FrontDoorSize;
	if (P.WindowSize.X > 1.0f)
	{
		Module->WindowSize = P.WindowSize;
	}
	Module->FinishSpawning(Xf);
#if WITH_EDITOR
	Module->SetActorLabel(P.Label.Replace(TEXT(" "), TEXT("_")).Replace(TEXT("["), TEXT("")).Replace(TEXT("]"), TEXT("")).Replace(TEXT("&"), TEXT("And")));
#endif
	Track(Module);
	return Module;
}

AActor* AMarsStationGenerator::SpawnStationAt(UClass* StationClass, AMarsBaseModule* Module, const FVector& LocalPos, float LocalYaw)
{
	if (!StationClass || !Module)
	{
		return nullptr;
	}
	const FTransform World = FTransform(FRotator(0.0f, LocalYaw, 0.0f), LocalPos) * Module->GetActorTransform();
	AMarsStationBase* Station = GetWorld()->SpawnActorDeferred<AMarsStationBase>(StationClass, World, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (Station)
	{
		Station->TargetModule = Module;
		Station->FinishSpawning(World);
		Track(Station);
	}
	return Station;
}

AActor* AMarsStationGenerator::SpawnStation(UClass* StationClass, AMarsBaseModule* Module, float LocalX, int32 WallSide, float ExtraYaw)
{
	if (!StationClass || !Module)
	{
		return nullptr;
	}
	const AMarsStationBase* Cdo = GetDefault<AMarsStationBase>(StationClass);
	const float Depth = Cdo ? Cdo->ConsoleSize.X : 60.0f;
	const float Y = WallSide * (Module->RoomSize.Y * 0.5f - Depth * 0.5f - 8.0f);
	// Never stand a console in a side doorway (J-4's status panel used to block the stairwell door): slide it
	// along the wall until it clears the opening with room to walk past.
	const bool bDoor = WallSide < 0 ? Module->bLeftDoorway : Module->bRightDoorway;
	if (bDoor)
	{
		const float DoorX = WallSide < 0 ? Module->LeftDoorwayOffset : Module->RightDoorwayOffset;
		const FVector2D DoorSz = (WallSide > 0 && Module->RightDoorwaySize.X > 1.0f) ? Module->RightDoorwaySize : Module->SideDoorwaySize;
		const float HalfW = (Cdo ? Cdo->ConsoleSize.Y : 70.0f) * 0.5f;
		const float Need = DoorSz.X * 0.5f + HalfW + 45.0f;
		if (FMath::Abs(LocalX - DoorX) < Need)
		{
			const float Lim = Module->RoomSize.X * 0.5f - HalfW - 15.0f;
			const float Pref = LocalX >= DoorX ? 1.0f : -1.0f;
			float NewX = DoorX + Pref * Need;
			if (FMath::Abs(NewX) > Lim)
			{
				NewX = DoorX - Pref * Need;
			}
			static bool bFlipping = false;
			if (FMath::Abs(NewX) <= Lim || bFlipping)
			{
				NewX = FMath::Clamp(NewX, -Lim, Lim);
				UE_LOG(LogTemp, Log, TEXT("SpawnStation: %s moved %.0f -> %.0f clear of the doorway in %s"), *StationClass->GetName(), LocalX, NewX, *Module->GetModuleName());
				LocalX = NewX;
			}
			else
			{
				UE_LOG(LogTemp, Log, TEXT("SpawnStation: %s moved to the opposite wall in %s (doorway)"), *StationClass->GetName(), *Module->GetModuleName());
				TGuardValue<bool> Guard(bFlipping, true);
				return SpawnStation(StationClass, Module, LocalX, -WallSide, ExtraYaw);
			}
		}
	}
	return SpawnStationAt(StationClass, Module, FVector(LocalX, Y, 0.0f), (WallSide < 0 ? 90.0f : -90.0f) + ExtraYaw);
}

AActor* AMarsStationGenerator::SpawnPropAt(uint8 PropKind, AMarsBaseModule* Module, const FVector& LocalPos, const FRotator& LocalRot, float Scale, bool bCollision)
{
	if (!Module)
	{
		return nullptr;
	}
	const FTransform World = FTransform(LocalRot, LocalPos) * Module->GetActorTransform();
	AMarsPropBuilder* Prop = GetWorld()->SpawnActorDeferred<AMarsPropBuilder>(AMarsPropBuilder::StaticClass(), World, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (Prop)
	{
		Prop->Kind = static_cast<EMarsPropKind>(PropKind);
		Prop->Scale = Scale;
		Prop->bCollision = bCollision;
		Prop->FinishSpawning(World);
		Track(Prop);
	}
	return Prop;
}

AActor* AMarsStationGenerator::SpawnKeepsake(uint8 Kind, AMarsBaseModule* Module, const FVector& LocalPos, float LocalYaw)
{
	if (!Module)
	{
		return nullptr;
	}
	const FTransform World = FTransform(FRotator(0.0f, LocalYaw, 0.0f), LocalPos) * Module->GetActorTransform();
	AMarsKeepsake* Item = GetWorld()->SpawnActorDeferred<AMarsKeepsake>(AMarsKeepsake::StaticClass(), World, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (Item)
	{
		Item->Kind = static_cast<EMarsKeepsake>(Kind);
		Item->FinishSpawning(World);
		Track(Item);
	}
	return Item;
}

AActor* AMarsStationGenerator::SpawnProp(uint8 PropKind, AMarsBaseModule* Module, float LocalX, int32 WallSide, float Inset, float Scale)
{
	if (!Module)
	{
		return nullptr;
	}
	const float Y = WallSide * (Module->RoomSize.Y * 0.5f - Inset);
	return SpawnPropAt(PropKind, Module, FVector(LocalX, Y, 0.0f), FRotator(0.0f, WallSide < 0 ? 90.0f : -90.0f, 0.0f), Scale, true);
}

AActor* AMarsStationGenerator::SpawnPlanter(AMarsBaseModule* Module, const FVector& LocalPos, float LocalYaw, uint8 Style, uint8 Species, uint8 SecondSpecies,
	const FVector& Size, float PlantScale, const FLinearColor& Color)
{
	if (!Module)
	{
		return nullptr;
	}
	const FTransform World = FTransform(FRotator(0.0f, LocalYaw, 0.0f), LocalPos) * Module->GetActorTransform();
	AMarsHydroponicPlanter* Planter = GetWorld()->SpawnActorDeferred<AMarsHydroponicPlanter>(AMarsHydroponicPlanter::StaticClass(), World, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (Planter)
	{
		Planter->Style = static_cast<EMarsPlanterStyle>(Style);
		Planter->Species = static_cast<EMarsFlora>(Species);
		Planter->SecondSpecies = static_cast<EMarsFlora>(SecondSpecies);
		Planter->bMixSpecies = Species != SecondSpecies;
		Planter->Size = Size;
		Planter->PlantScale = PlantScale;
		Planter->ContainerColor = Color;
		Planter->Seed = static_cast<int32>(GetTypeHash(LocalPos) & 0xffff);
		Planter->FinishSpawning(World);
		Track(Planter);
	}
	return Planter;
}

bool AMarsStationGenerator::WallSpotFree(const AMarsBaseModule* Module, float LocalX, int32 WallSide, float Clearance)
{
	if (!Module)
	{
		return false;
	}
	const bool bDoor = WallSide < 0 ? (Module->bLeftDoorway || Module->bLeftWindow) : Module->bRightDoorway;
	const float DoorX = WallSide < 0 ? Module->LeftDoorwayOffset : Module->RightDoorwayOffset;
	return !(bDoor && FMath::Abs(LocalX - DoorX) < Clearance);
}

namespace
{
	void GatherKeepClear(const AMarsBaseModule* M, const TMap<const AMarsBaseModule*, TArray<FBox2D>>& Extra, TArray<FBox2D>& Out)
	{
		auto Hole = [&Out](const FVector4& R)
		{
			const FVector2D C(R.X, R.Y), H(R.Z * 0.5f + 6.0f, R.W * 0.5f + 6.0f);
			Out.Add(FBox2D(C - H, C + H));
		};
		if (M->bFloorOpening) { Hole(M->FloorOpeningRect); }
		if (M->bCeilingOpening) { Hole(M->CeilingOpeningRect); }
		if (const TArray<FBox2D>* More = Extra.Find(M))
		{
			Out.Append(*More);
		}
	}
}

bool AMarsStationGenerator::IsKeptClear(const AMarsBaseModule* M, const FVector2D& Center, const FVector2D& Half) const
{
	if (!M)
	{
		return false;
	}
	TArray<FBox2D> Rects;
	GatherKeepClear(M, KeepClear, Rects);
	const FBox2D Me(Center - Half, Center + Half);
	for (const FBox2D& R : Rects)
	{
		if (R.Intersect(Me))
		{
			return true;
		}
	}
	return false;
}

TArray<FVector2D> AMarsStationGenerator::ClearSpans(const AMarsBaseModule* M, float X0, float X1, float Y, float HalfY) const
{
	TArray<FVector2D> Spans = { FVector2D(X0, X1) };
	if (!M)
	{
		return Spans;
	}
	TArray<FBox2D> Rects;
	GatherKeepClear(M, KeepClear, Rects);
	for (const FBox2D& R : Rects)
	{
		if (R.Max.Y < Y - HalfY || R.Min.Y > Y + HalfY)
		{
			continue;   // the band misses this rect
		}
		TArray<FVector2D> Next;
		for (const FVector2D& S : Spans)
		{
			if (R.Max.X <= S.X || R.Min.X >= S.Y)
			{
				Next.Add(S);
				continue;
			}
			if (R.Min.X - S.X > 30.0f) { Next.Add(FVector2D(S.X, R.Min.X)); }
			if (S.Y - R.Max.X > 30.0f) { Next.Add(FVector2D(R.Max.X, S.Y)); }
		}
		Spans = MoveTemp(Next);
	}
	return Spans;
}

AActor* AMarsStationGenerator::SpawnPickup(EMarsItemType Item, int32 Count, AMarsBaseModule* Module, const FVector& LocalPos)
{
	if (!Module)
	{
		return nullptr;
	}
	const FTransform World = FTransform(LocalPos) * Module->GetActorTransform();
	AMarsPickup* Pickup = GetWorld()->SpawnActorDeferred<AMarsPickup>(AMarsPickup::StaticClass(), World, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (Pickup)
	{
		Pickup->ItemType = Item;
		Pickup->Count = Count;
		Pickup->FinishSpawning(World);
		Track(Pickup);
	}
	return Pickup;
}

// ----------------------------------------------------------------------------
// Detail pass: ribs, ceiling services, valves
// ----------------------------------------------------------------------------

void AMarsStationGenerator::SpawnVentHatches(AMarsBaseModule* Shaft)
{
	if (!Shaft)
	{
		return;
	}
	const float T = Shaft->WallThickness;
	for (const float End : { -1.0f, 1.0f })
	{
		// In the shaft's end wall, +X pointing into the shaft; the room's wall is set against the end wall outside.
		const FTransform Xf = FTransform(FRotator(0.0f, End < 0.0f ? 0.0f : 180.0f, 0.0f), FVector(End * (Shaft->RoomSize.X * 0.5f + T * 0.5f), 0.0f, 0.0f))
			* Shaft->GetActorTransform();
		if (AMarsVentHatch* Hatch = GetWorld()->SpawnActorDeferred<AMarsVentHatch>(AMarsVentHatch::StaticClass(), Xf, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
		{
			Hatch->Opening = Shaft->DoorwaySize;
			Hatch->InnerDepth = T * 0.5f;
			Hatch->OuterDepth = T * 1.5f;
			Hatch->ShaftHalfWidth = Shaft->RoomSize.Y * 0.5f;
			Hatch->ShaftLength = Shaft->RoomSize.X;
			Hatch->Shaft = Shaft;
			Hatch->Label = End < 0.0f ? TEXT("M-1 DOME") : TEXT("M-1 COMM");
			Hatch->FinishSpawning(Xf);
			Track(Hatch);
		}
	}
}

void AMarsStationGenerator::AddDetail(AMarsBaseModule* M, bool bDuct)
{
	if (!M || !bEnvironmentDetail)
	{
		return;
	}
	const float L = M->RoomSize.X, W = M->RoomSize.Y, H = M->RoomSize.Z;

	// Ceiling services: coolant pipe runs along one side, cable tray along the other.
	const int32 Runs = FMath::Max(FMath::FloorToInt(L / 400.0f), 1);
	const float Start = -Runs * 200.0f;
	for (int32 i = 0; i < Runs; ++i)
	{
		const float PipeScale = bDuct ? 0.7f : 0.8f;
		// The run's wall plates sit 20 (scaled) behind its first line: put them on the wall.
		const FVector PipeAt(Start + i * 400.0f, -W * 0.5f + 20.0f * PipeScale, H - (bDuct ? 14.0f : 82.0f));
		if (IsKeptClear(M, FVector2D(PipeAt.X + 200.0f * PipeScale, PipeAt.Y + 10.0f), FVector2D(200.0f * PipeScale, 22.0f)))
		{
			continue;   // e.g. over a stair: it would run through the climber's head
		}
		SpawnPropAt(K(EMarsPropKind::PipeRun), M, PipeAt, FRotator::ZeroRotator, PipeScale, false);
	}
	if (bDuct)
	{
		// Shaft bays: frame ribs against the walls and ceiling, floor grating over the cable trench, conduit,
		// and a caged lamp every other bay.
		const int32 Bays = FMath::Max(FMath::FloorToInt(L / 120.0f), 1);
		const float BayLen = L / Bays;
		for (int32 b = 0; b < Bays; ++b)
		{
			SpawnPropTinted(K(EMarsPropKind::VentShaftFrame), M, FVector(-L * 0.5f + BayLen * (b + 0.5f), 0.0f, 0.0f), FRotator::ZeroRotator,
				(b % 2) ? FLinearColor::White : FLinearColor::Black, FVector(BayLen, W, H));
		}
		return;
	}

	// Structural ribs along both walls (skip near doorways in the side walls).
	for (float X = -L * 0.5f + 70.0f; X <= L * 0.5f - 70.0f; X += 260.0f)
	{
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			const bool bHasDoor = Side < 0 ? (M->bLeftDoorway || M->bLeftWindow) : M->bRightDoorway;
			const float DoorX = Side < 0 ? M->LeftDoorwayOffset : M->RightDoorwayOffset;
			if ((bHasDoor && FMath::Abs(X - DoorX) < 200.0f) || IsKeptClear(M, FVector2D(X, Side * (W * 0.5f - 7.0f)), FVector2D(12.0f, 5.0f)))
			{
				continue;
			}
			SpawnPropAt(K(EMarsPropKind::StructuralRib), M, FVector(X, Side * (W * 0.5f - 7.0f), 0.0f), FRotator(0.0f, Side < 0 ? 90.0f : -90.0f, 0.0f), H / 300.0f, true);
		}
	}
	DecorateSector(M);
}

void AMarsStationGenerator::PopulateModule(AMarsBaseModule* M, bool bDuct)
{
	if (!M)
	{
		return;
	}
	AddDetail(M, bDuct);
	if (bDuct)
	{
		return;
	}
	const float HL = M->RoomSize.X * 0.5f;
	const float HW = M->RoomSize.Y * 0.5f;

	switch (M->ModuleType)
	{
	case EMarsModuleType::AirlockDecon:
		SpawnStation(AAirlockPanelStation::StaticClass(), M, 120.0f, +1);
		SpawnStation(ADustScrubberStation::StaticClass(), M, -150.0f, +1);
		SpawnStation(AMarsPackagingUnit::StaticClass(), M, -12.0f, +1);   // rover samples -> containment crates
		break;

	case EMarsModuleType::EvaPrep:
		SpawnStation(ASuitRackStation::StaticClass(), M, -180.0f, -1);
		SpawnStation(AO2RefillStation::StaticClass(), M, 170.0f, -1);
		SpawnStation(AModuleStatusPanel::StaticClass(), M, 0.0f, +1);
		SpawnProp(K(EMarsPropKind::ValveWheel), M, 250.0f, +1, 12.0f);
		SpawnLocker(M, -220.0f, +1, K(EMarsPropKind::WallLocker), TEXT("EVA SUPPLY"), { { EMarsItemType::O2Canister, 2 }, { EMarsItemType::SealantCartridge, 1 } });
		break;

	case EMarsModuleType::AeroponicBioDome:
	{
		SpawnProp(K(EMarsPropKind::PhotobioreactorRack), M, -380.0f, -1, 45.0f);
		SpawnProp(K(EMarsPropKind::PhotobioreactorRack), M, 380.0f, -1, 45.0f);
		SpawnProp(K(EMarsPropKind::PhotobioreactorRack), M, 380.0f, +1, 45.0f);
		if (!M->bRightDoorway || FMath::Abs(M->RightDoorwayOffset + 380.0f) > 260.0f)
		{
			SpawnProp(K(EMarsPropKind::PhotobioreactorRack), M, -380.0f, +1, 45.0f);
		}
		SpawnStation(ACo2ScrubberStation::StaticClass(), M, 0.0f, +1);
		SpawnStation(AWaterDispenserStation::StaticClass(), M, 0.0f, -1);
		SpawnStation(AChlorellaHarvesterStation::StaticClass(), M, HL - 120.0f, -1);
		// Hydroponic bays: two rows of UV-lit racks either side of the central walkway, sealed specimen terrarium.
		// The first rack on the +Y side is the one you tend (Sol routine).
		for (int32 r = 0; r < 3; ++r)
		{
			const float X = -260.0f + r * 220.0f;
			if (r == 0)
			{
				SpawnStationAt(AMarsHydroponicsBay::StaticClass(), M, FVector(X, 150.0f, 0.0f), 0.0f);
			}
			else
			{
				SpawnPropAt(K(EMarsPropKind::HydroponicRack), M, FVector(X, 150.0f, 0.0f), FRotator::ZeroRotator, 1.0f, true);
			}
			SpawnPropAt(K(EMarsPropKind::HydroponicRack), M, FVector(X, -150.0f, 0.0f), FRotator::ZeroRotator, 1.0f, true);
		}
		SpawnPropAt(K(EMarsPropKind::Terrarium), M, FVector(420.0f, 150.0f, 0.0f), FRotator(0, 90, 0), 1.0f, true);

		// The watering can for the tended rack, on the floor by the rack's end.
		{
			const FTransform CanXf = FTransform(FRotator(0.0f, 205.0f, 0.0f), FVector(-372.0f, 132.0f, 0.0f)) * M->GetActorTransform();
			if (AMarsWateringCan* Can = GetWorld()->SpawnActorDeferred<AMarsWateringCan>(AMarsWateringCan::StaticClass(), CanXf, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
			{
				Can->FinishSpawning(CanXf);
				Track(Can);
			}
		}
		// Flower troughs along both walls between the bioreactors and the centre stations, and a raised bed
		// of dwarf sunflowers and wheat in the far corner: colour, scent and something that is not a crop.
		{
			const uint8 Trough = static_cast<uint8>(EMarsPlanterStyle::Trough);
			struct FTroughSpot { float X; int32 Side; EMarsFlora A; EMarsFlora B; };
			const FTroughSpot Troughs[] =
			{
				{ -190.0f, +1, EMarsFlora::Zinnia, EMarsFlora::Marigold },
				{ 190.0f, +1, EMarsFlora::Nasturtium, EMarsFlora::Zinnia },
				{ -190.0f, -1, EMarsFlora::Marigold, EMarsFlora::Nasturtium },
				{ 190.0f, -1, EMarsFlora::Zinnia, EMarsFlora::Marigold },
			};
			for (const FTroughSpot& T : Troughs)
			{
				if (WallSpotFree(M, T.X, T.Side, 180.0f))
				{
					SpawnPlanter(M, FVector(T.X, T.Side * (HW - 52.0f), 0.0f), 0.0f, Trough, static_cast<uint8>(T.A), static_cast<uint8>(T.B),
						FVector(150.0f, 44.0f, 52.0f), 1.25f, FLinearColor(0.86f, 0.86f, 0.84f));
				}
			}
			// The far corner of whichever side wall is free of the maintenance-duct door / window.
			const int32 BedSide = WallSpotFree(M, -580.0f, +1, 200.0f) ? +1 : (WallSpotFree(M, -580.0f, -1, 200.0f) ? -1 : 0);
			if (BedSide != 0)
			{
				SpawnPlanter(M, FVector(-580.0f, BedSide * (HW - 66.0f), 0.0f), 0.0f, static_cast<uint8>(EMarsPlanterStyle::RaisedBed), static_cast<uint8>(EMarsFlora::Sunflower),
					static_cast<uint8>(EMarsFlora::Wheat), FVector(170.0f, 80.0f, 40.0f), 1.0f, FLinearColor(0.42f, 0.36f, 0.3f));
			}
			else
			{
				UE_LOG(LogMarsSurvival, Log, TEXT("Bio-Dome: no free wall for the sunflower bed"));
			}
		}
		break;
	}

	case EMarsModuleType::XenobiologyLab:
		SpawnStation(AXenoAnalyzerStation::StaticClass(), M, -250.0f, -1);
		SpawnStation(AMicroscopeStation::StaticClass(), M, 250.0f, -1);
		SpawnStation(AContainmentBoxStation::StaticClass(), M, -60.0f, +1);
		SpawnStation(AModuleStatusPanel::StaticClass(), M, 330.0f, +1);
		SpawnPropAt(K(EMarsPropKind::Terrarium), M, FVector(150.0f, 130.0f, 0.0f), FRotator(0, 90, 0), 1.0f, true);
		SpawnPropAt(K(EMarsPropKind::GlassPartition), M, FVector(-400.0f, 192.0f, 0.0f), FRotator::ZeroRotator, 1.0f, true);   // clear of the J-2 doorway
		SpawnPropAt(K(EMarsPropKind::HydroponicRack), M, FVector(-120.0f, -110.0f, 0.0f), FRotator(0, 90, 0), 0.8f, true); // culture test rack
		SpawnLocker(M, 0.0f, -1, K(EMarsPropKind::WallLocker), TEXT("SAMPLE CABINET"), { { EMarsItemType::RockSample, 1 }, { EMarsItemType::RegolithSample, 1 } });
		break;

	case EMarsModuleType::MedicalBay:
		SpawnStationAt(ADiagnosticScannerBed::StaticClass(), M, FVector(-100.0f, HW - 70.0f, 0.0f), 0.0f);
		SpawnStation(ABioprinterStation::StaticClass(), M, -200.0f, -1);
		SpawnStation(AModuleStatusPanel::StaticClass(), M, 200.0f, -1);
		SpawnStation(AMarsSaveTerminal::StaticClass(), M, 300.0f, +1);
		SpawnPropAt(K(EMarsPropKind::GlassPartition), M, FVector(150.0f, 180.0f, 0.0f), FRotator::ZeroRotator, 1.0f, true);
		SpawnStation(AMarsMedicalDatabase::StaticClass(), M, 0.0f, -1);
		// The form he signed at the pre-flight medical, on a clipboard by the database.
		if (WallSpotFree(M, 100.0f, -1, 60.0f))
		{
			SpawnKeepsake(static_cast<uint8>(EMarsKeepsake::ConsentForm), M, FVector(100.0f, -HW + 14.0f, 140.0f), 90.0f);
		}
		SpawnLocker(M, 380.0f, -1, K(EMarsPropKind::MedCabinet), TEXT("MED CABINET"), { { EMarsItemType::IodinePills, 2 }, { EMarsItemType::MethyleneBlueCartridge, 1 } });
		if (WallSpotFree(M, -HL + 50.0f, +1, 160.0f))
		{
			// Somebody's orchid, still flowering. The crew kept it alive between shifts.
			SpawnPlanter(M, FVector(-HL + 50.0f, HW - 55.0f, 0.0f), 30.0f, static_cast<uint8>(EMarsPlanterStyle::Pot), static_cast<uint8>(EMarsFlora::Orchid),
				static_cast<uint8>(EMarsFlora::Orchid), FVector(32.0f, 32.0f, 28.0f), 1.0f, FLinearColor(0.88f, 0.87f, 0.84f));
		}
		break;

	case EMarsModuleType::StorageCommRelay:
		SpawnStation(ARtgCoreStation::StaticClass(), M, -300.0f, -1);
		SpawnStation(AFoodLockerStation::StaticClass(), M, 260.0f, -1);
		SpawnStation(ACommRelayTerminal::StaticClass(), M, -120.0f, +1);
		SpawnStation(ADishAlignmentTerminal::StaticClass(), M, 150.0f, +1);
		SpawnStation(AMarsSaveTerminal::StaticClass(), M, -440.0f, -1);
		SpawnProp(K(EMarsPropKind::ServerRack), M, -60.0f, -1, 40.0f);
		SpawnProp(K(EMarsPropKind::ServerRack), M, 40.0f, -1, 40.0f);
		// Engineering corner: RTG + grid routing. Supplies on racks and in lockers (story: "Supply" lockers).
		SpawnLocker(M, 380.0f, +1, K(EMarsPropKind::CargoRack), TEXT("CARGO RACK A"), { { EMarsItemType::QuantumTransistor, 1 }, { EMarsItemType::SpareParts, 2 } }, TEXT("Supply"));
		SpawnLocker(M, -180.0f, -1, K(EMarsPropKind::WallLocker), TEXT("RATIONS"), { { EMarsItemType::WaterPouch, 2 }, { EMarsItemType::FoodRation, 2 } }, TEXT("Supply"));
		SpawnLocker(M, 150.0f, -1, K(EMarsPropKind::WallLocker), TEXT("ARMORY"), { { EMarsItemType::Ammo9mm, 33 }, { EMarsItemType::SealantCartridge, 2 } }, TEXT("Supply"));
		{
			// Grid routing terminal next to the RTG, on whichever wall is free of the duct door.
			const bool bDoorClash = M->bRightDoorway && FMath::Abs(M->RightDoorwayOffset + 330.0f) < 220.0f;
			SpawnStation(AMarsPowerRoutingTerminal::StaticClass(), M, bDoorClash ? 260.0f : -330.0f, +1);
		}
		break;

	case EMarsModuleType::RingCorridor:
		SpawnProp(K(EMarsPropKind::ValveWheel), M, FMath::Min(120.0f, HL - 60.0f), -1, 12.0f);
		break;

	case EMarsModuleType::CrewQuarters:
		// The bunk you sleep in, a second (empty) bunk, personal lockers.
		SpawnStationAt(AMarsBunkStation::StaticClass(), M, FVector(-HL + 200.0f, -HW + 58.0f, 0.0f), 0.0f);
		SpawnPropAt(K(EMarsPropKind::Bunk), M, FVector(-HL + 450.0f, -HW + 58.0f, 0.0f), FRotator::ZeroRotator, 1.0f, true);
		// Home, at the head of your bunk: Mom's letter on your footlocker, June's drawing taped to the wall above it.
		SpawnKeepsake(static_cast<uint8>(EMarsKeepsake::MotherLetter), M, FVector(-HL + 46.0f, -HW + 42.0f, 23.0f), 0.0f);
		if (WallSpotFree(M, -HL + 30.0f, -1, 40.0f))
		{
			SpawnKeepsake(static_cast<uint8>(EMarsKeepsake::NieceDrawing), M, FVector(-HL + 30.0f, -HW + 5.0f, 118.0f), 90.0f);
		}
		SpawnLocker(M, -HL + 160.0f, +1, K(EMarsPropKind::WallLocker), TEXT("PERSONAL LOCKER"), { { EMarsItemType::FoodRation, 1 }, { EMarsItemType::WaterPouch, 1 }, { EMarsItemType::IodinePills, 1 } });
		SpawnLocker(M, -HL + 270.0f, +1, K(EMarsPropKind::WallLocker), TEXT("CREW LOCKER (EVACUATED)"), {});
		SpawnStation(AModuleStatusPanel::StaticClass(), M, 120.0f, +1);
		SpawnStation(AMarsRestTerminal::StaticClass(), M, 300.0f, +1);
		SpawnStation(AMarsCctvBank::StaticClass(), M, 280.0f, -1);
		// Off-duty corner: rec cabinet between the spare bunk and the CCTV desk, exercise rig along the far wall.
		SpawnStation(AMarsRecConsole::StaticClass(), M, 115.0f, -1);
		SpawnStationAt(AMarsExerciseRig::StaticClass(), M, FVector(-70.0f, HW - 75.0f, 0.0f), 0.0f);
		// Living plants in the living space: an orchid by the bunks, a fern in the far corner.
		if (WallSpotFree(M, -HL + 55.0f, +1, 160.0f))
		{
			SpawnPlanter(M, FVector(-HL + 55.0f, HW - 55.0f, 0.0f), 0.0f, static_cast<uint8>(EMarsPlanterStyle::Pot), static_cast<uint8>(EMarsFlora::Orchid),
				static_cast<uint8>(EMarsFlora::Orchid), FVector(34.0f, 34.0f, 30.0f), 1.0f, FLinearColor(0.9f, 0.9f, 0.88f));
		}
		if (WallSpotFree(M, HL - 60.0f, -1, 160.0f))
		{
			SpawnPlanter(M, FVector(HL - 60.0f, -HW + 60.0f, 0.0f), 0.0f, static_cast<uint8>(EMarsPlanterStyle::Pot), static_cast<uint8>(EMarsFlora::Fern),
				static_cast<uint8>(EMarsFlora::Fern), FVector(46.0f, 46.0f, 40.0f), 1.1f, FLinearColor(0.62f, 0.3f, 0.18f));
		}
		break;

	default:
		break;
	}
}

// ----------------------------------------------------------------------------
// Layout
// ----------------------------------------------------------------------------

void AMarsStationGenerator::GenerateStation()
{
	ClearStation();
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	auto MakePlan = [](UClass* Class, EMarsModuleType Type, const FVector& Size, const FString& Label)
	{
		FPlan P;
		P.Class = Class;
		P.Type = Type;
		P.Size = Size;
		P.Label = Label;
		return P;
	};
	int32 CorridorIndex = 1;
	auto Corridor = [&](float InteriorLength)
	{
		return MakePlan(AMarsBaseModule::StaticClass(), EMarsModuleType::RingCorridor,
			FVector(FMath::Max(InteriorLength, 120.0f), CorridorSize.Y, CorridorSize.Z), FString::Printf(TEXT("RING CORRIDOR R-%d"), CorridorIndex++));
	};

	const FPlan Eva  = MakePlan(AMarsBaseModule::StaticClass(), EMarsModuleType::EvaPrep, FVector(800, 600, 320), TEXT("[SEC-02] EVA PREP BAY"));
	const FPlan Dome = MakePlan(ABioDomeModule::StaticClass(), EMarsModuleType::AeroponicBioDome, FVector(1400, 900, 450), TEXT("[SEC-03] AEROPONIC BIO-DOME"));
	const FPlan Xeno = MakePlan(AMarsBaseModule::StaticClass(), EMarsModuleType::XenobiologyLab, FVector(1000, 600, 320), TEXT("[SEC-04] XENOBIOLOGY LAB"));
	const FPlan Med  = MakePlan(AMedicalBayModule::StaticClass(), EMarsModuleType::MedicalBay, FVector(900, 600, 320), TEXT("[SEC-05] MED-BAY"));
	const FPlan Comm = MakePlan(ACommRelayModule::StaticClass(), EMarsModuleType::StorageCommRelay, FVector(1000, 700, 340), TEXT("[SEC-06] STORAGE & COMM-RELAY"));
	FPlan Lock       = MakePlan(AAirlockModule::StaticClass(), EMarsModuleType::AirlockDecon, FVector(500, 400, 300), TEXT("[SEC-01] AIRLOCK & DECON"));

	// Sides of the ring (travel yaw): A +X (0), B +Y (90), C -X (180), D -Y (270).
	TArray<FPlan> Sides[4] = { { Eva, Dome }, { Xeno }, { Med, Comm }, {} };
	auto SideLength = [](const TArray<FPlan>& Side)
	{
		float L = 0.0f;
		for (const FPlan& S : Side) { L += S.Size.X + 2.0f * WallT; }
		return L;
	};
	const float LA = SideLength(Sides[0]);
	const float LC = SideLength(Sides[2]);
	if (FMath::Abs(LA - LC) > 1.0f)
	{
		(LA < LC ? Sides[0] : Sides[2]).Add(Corridor(FMath::Abs(LA - LC) - 2.0f * WallT));
	}
	Sides[3].Add(MakePlan(AMarsBaseModule::StaticClass(), EMarsModuleType::CrewQuarters, FVector(SideLength(Sides[1]) - 2.0f * WallT, 600.0f, 320.0f), TEXT("[SEC-07] COMMAND & CREW QUARTERS")));
	const float SideAB = FMath::Max(SideLength(Sides[0]), SideLength(Sides[2]));
	const float SideBD = FMath::Max(SideLength(Sides[1]), SideLength(Sides[3]));

	const float J = JunctionSize;
	const float W = J + 2.0f * WallT + SideAB;
	const float H = J + 2.0f * WallT + SideBD;
	const FVector Origin = GetActorLocation();
	const float Yaws[4] = { 0.0f, 90.0f, 180.0f, 270.0f };

	FVector JC[4];
	JC[0] = Origin + FVector(-W * 0.5f, -H * 0.5f, 0.0f);
	JC[1] = JC[0] + DirFromYaw(Yaws[0]) * W;
	JC[2] = JC[1] + DirFromYaw(Yaws[1]) * H;
	JC[3] = JC[2] + DirFromYaw(Yaws[2]) * W;

	// ---- Pass 1: plan every ring segment ----
	TArray<FPlan> Ring;
	for (int32 s = 0; s < 4; ++s)
	{
		FPlan JP = MakePlan(AMarsBaseModule::StaticClass(), EMarsModuleType::RingCorridor, FVector(J, J, 320), FString::Printf(TEXT("JUNCTION J-%d"), s + 1));
		JP.Center = JC[s];
		JP.Yaw = Yaws[(s + 3) % 4];
		JP.bFront = (s == 0); // airlock spur
		JP.bBack = true;
		JP.bRight = true;
		JP.bJunction = true;
		JP.JunctionIndex = s;
		Ring.Add(JP);

		const FVector Dir = DirFromYaw(Yaws[s]);
		FVector Cursor = JC[s] + Dir * (J * 0.5f + WallT);
		for (FPlan Seg : Sides[s])
		{
			Seg.Center = Cursor + Dir * (Seg.Size.X * 0.5f + WallT);
			Seg.Yaw = Yaws[s];
			Cursor = Seg.Center + Dir * (Seg.Size.X * 0.5f + WallT);
			Ring.Add(Seg);
		}
	}

	// Doorway signage: name of the next / previous sector around the ring.
	for (int32 i = 0; i < Ring.Num(); ++i)
	{
		const FString& Next = Ring[(i + 1) % Ring.Num()].Label;
		const FString& Prev = Ring[(i - 1 + Ring.Num()) % Ring.Num()].Label;
		FPlan& P = Ring[i];
		if (P.bJunction)
		{
			P.BackSign = TEXT("< ") + Prev;
			P.RightSign = Next + TEXT("  >");
			P.LeftSign = P.Label;
			P.FrontSign = P.bFront ? TEXT("SEC-01 AIRLOCK / SURFACE  >") : TEXT("");
		}
		else
		{
			P.FrontSign = Next + TEXT("  >");
			P.BackSign = TEXT("< ") + Prev;
		}
	}

	// ---- Maintenance duct: Bio-Dome <-> Storage & Comm across the courtyard ----
	FPlan* DomePlan = Ring.FindByPredicate([](const FPlan& P) { return P.Type == EMarsModuleType::AeroponicBioDome; });
	FPlan* CommPlan = Ring.FindByPredicate([](const FPlan& P) { return P.Type == EMarsModuleType::StorageCommRelay; });
	FPlan Duct;
	bool bHasDuct = false;
	if (DomePlan && CommPlan)
	{
		const float DomeLo = DomePlan->Center.X - DomePlan->Size.X * 0.5f, DomeHi = DomePlan->Center.X + DomePlan->Size.X * 0.5f;
		const float CommLo = CommPlan->Center.X - CommPlan->Size.X * 0.5f, CommHi = CommPlan->Center.X + CommPlan->Size.X * 0.5f;
		const float Lo = FMath::Max(DomeLo, CommLo) + 100.0f, Hi = FMath::Min(DomeHi, CommHi) - 100.0f;
		if (Hi > Lo)
		{
			const float DuctX = (Lo + Hi) * 0.5f;
			const FVector2D DuctDoor(DuctSize.X - 20.0f, DuctSize.Y - 15.0f);
			DomePlan->bRight = true;                                   // dome yaw 0: local +Y faces the courtyard
			DomePlan->RightOffset = DuctX - DomePlan->Center.X;
			DomePlan->SideDoorSize = DuctDoor;
			DomePlan->RightSign = TEXT("MAINT DUCT M-1  >  SEC-06");
			CommPlan->bRight = true;                                   // comm yaw 180: local +Y faces the courtyard
			CommPlan->RightOffset = -(DuctX - CommPlan->Center.X);
			CommPlan->SideDoorSize = DuctDoor;
			CommPlan->RightSign = TEXT("MAINT DUCT M-1  >  SEC-03");

			const float DomeFace = DomePlan->Center.Y + DomePlan->Size.Y * 0.5f + WallT;
			const float CommFace = CommPlan->Center.Y - CommPlan->Size.Y * 0.5f - WallT;
			Duct = MakePlan(AMarsBaseModule::StaticClass(), EMarsModuleType::RingCorridor,
				FVector(CommFace - DomeFace - 2.0f * WallT, DuctSize.X, DuctSize.Y), TEXT("MAINTENANCE DUCT M-1"));
			Duct.Center = FVector(DuctX, (DomeFace + CommFace) * 0.5f, Origin.Z);
			Duct.Yaw = 90.0f;
			Duct.DoorSize = DuctDoor;
			Duct.FrontSign = TEXT("SEC-06 COMM >");
			Duct.BackSign = TEXT("< SEC-03 DOME");
			Duct.bDuct = true;
			bHasDuct = Duct.Size.X > 100.0f;
		}
	}

	PlanUpperDeckLinks(Ring);

	// ---- Pass 2: spawn ----
	AMarsBaseModule* Airlock = nullptr;
	TArray<AMarsBaseModule*> RingModules;
	for (const FPlan& P : Ring)
	{
		AMarsBaseModule* Module = SpawnModule(P);
		RingModules.Add(Module);
		if (P.bJunction)
		{
			static const EStatusPanelMode PanelModes[4] = { EStatusPanelMode::LifeSupport, EStatusPanelMode::GridBreaker, EStatusPanelMode::ThermalControl, EStatusPanelMode::ModuleGauges };
			if (AModuleStatusPanel* Panel = Cast<AModuleStatusPanel>(SpawnStation(AModuleStatusPanel::StaticClass(), Module, 0.0f, -1)))
			{
				Panel->Mode = PanelModes[P.JunctionIndex];
			}
			AddDetail(Module, false);

			if (P.bFront && P.JunctionIndex == 0 && Module)   // J-4's front doorway is the vent chute, not an airlock
			{
				// SEC-01 Airlock spur with a viewport window in its -Y wall.
				const FVector Out = DirFromYaw(P.Yaw);
				Lock.Center = P.Center + Out * (J * 0.5f + WallT + Lock.Size.X * 0.5f + WallT);
				Lock.Yaw = P.Yaw;
				Lock.bLeftWindow = true;
				Lock.FrontSign = TEXT("SURFACE EXIT");
				Lock.BackSign = TEXT("< RING / JUNCTION J-1");
				Lock.RightSign = Lock.Label;
				Airlock = SpawnModule(Lock);
				PopulateModule(Airlock, false);
				AirlockExteriorPoint = Lock.Center + Out * (Lock.Size.X * 0.5f + WallT + 400.0f);
				SpawnReconPad(Airlock);

				if (Airlock)
				{
					// Exterior stencil above the outer hatch.
					const FVector SignPos = Lock.Center + Out * (Lock.Size.X * 0.5f + WallT + 3.0f) + FVector(0, 0, 270.0f);
					if (ATextRenderActor* Sign = World->SpawnActor<ATextRenderActor>(SignPos, FRotator(0.0f, P.Yaw, 0.0f)))
					{
						Sign->GetTextRender()->SetText(FText::FromString(TEXT("ARES-IV  //  SEC-01 AIRLOCK")));
						Sign->GetTextRender()->SetHorizontalAlignment(EHTA_Center);
						Sign->GetTextRender()->SetWorldSize(34.0f);
						Sign->GetTextRender()->SetTextRenderColor(FColor(255, 176, 48));
						Track(Sign);
					}

					// The player wakes up suited in the airlock, facing the viewport.
					if (bSpawnPlayerStart)
					{
						const FTransform StartXf = FTransform(FRotator(0.0f, -90.0f, 0.0f), FVector(-60.0f, 70.0f, 100.0f)) * Airlock->GetActorTransform();
						if (APlayerStart* Start = World->SpawnActor<APlayerStart>(StartXf.GetLocation(), StartXf.Rotator()))
						{
							Track(Start);
						}
					}

					// Shuttle on its pad, ~42 m beyond the viewport.
					const FVector ShuttlePos = (FTransform(FVector(0.0f, -4200.0f, 0.0f)) * Airlock->GetActorTransform()).GetLocation() + FVector(0, 0, 260.0f);
					const FVector Away = (ShuttlePos - Airlock->GetActorLocation()).GetSafeNormal2D();
					const FTransform ShuttleXf(FRotator(0.0f, Away.Rotation().Yaw, 0.0f), ShuttlePos);
					if (AMarsShuttle* Shuttle = World->SpawnActorDeferred<AMarsShuttle>(AMarsShuttle::StaticClass(), ShuttleXf, this))
					{
						Shuttle->FinishSpawning(ShuttleXf);
						Track(Shuttle);
					}
				}
			}
		}
		else
		{
			PopulateModule(Module, false);
		}

		if (Module && P.Type == EMarsModuleType::StorageCommRelay)
		{
			const FVector RoofPos = Module->GetActorLocation() + FVector(0, 0, P.Size.Z + WallT);
			const FTransform DishXf(FRotator(0, P.Yaw + 90.0f, 0), RoofPos);
			if (AMarsPropBuilder* Dish = World->SpawnActorDeferred<AMarsPropBuilder>(AMarsPropBuilder::StaticClass(), DishXf, this))
			{
				Dish->Kind = EMarsPropKind::Dish;
				Dish->Scale = 1.5f;
				Dish->FinishSpawning(DishXf);
				Track(Dish);
			}
		}
	}

	// ---- Interactive bulkhead doors on every ring connection (each module's back doorway) ----
	for (AMarsBaseModule* M : RingModules)
	{
		if (!M || !M->bBackDoorway)
		{
			continue;
		}
		const FTransform DoorXf = FTransform(FVector(-M->RoomSize.X * 0.5f - M->WallThickness * 0.5f, 0.0f, 0.0f)) * M->GetActorTransform();
		if (AMarsBulkheadDoor* Door = World->SpawnActorDeferred<AMarsBulkheadDoor>(AMarsBulkheadDoor::StaticClass(), DoorXf, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
		{
			Door->DoorSize = M->DoorwaySize;
			Door->Compartment = M;
			Door->Accent = M->SectorColor;
			Door->FinishSpawning(DoorXf);
			Track(Door);
		}
	}

	// ---- Floor 2: the upper deck over side D (rooms, stair tower, ladder chute, roof catwalk) ----
	BuildUpperDeck(Ring, RingModules);

	// ---- Exterior: armoured shell, rooftop services, geodesic greenhouse on the Bio-Dome ----
	for (int32 i = 0; i < Ring.Num(); ++i)
	{
		DecorateExterior(RingModules.IsValidIndex(i) ? RingModules[i] : nullptr);
	}
	if (Airlock)
	{
		const float T = Airlock->WallThickness;
		SpawnPropTinted(K(EMarsPropKind::DockingCollar), Airlock, FVector(Airlock->RoomSize.X * 0.5f + T, 0.0f, 0.0f), FRotator::ZeroRotator, FLinearColor::White,
			FVector(Airlock->DoorwaySize.X, 10.0f, Airlock->DoorwaySize.Y));
		DecorateExterior(Airlock);
	}
	// Floodlight masts at the outer corners, with real lights over the pads and the ring.
	for (int32 c = 0; c < 4; ++c)
	{
		const FVector Out = (JC[c] - Origin).GetSafeNormal2D();
		const FVector MastPos = JC[c] + Out * (J * 0.5f + 650.0f);
		const FTransform MastXf(FRotator(0.0f, (-Out).Rotation().Yaw, 0.0f), FVector(MastPos.X, MastPos.Y, 0.0f));
		if (AMarsPropBuilder* Mast = World->SpawnActorDeferred<AMarsPropBuilder>(AMarsPropBuilder::StaticClass(), MastXf, this))
		{
			Mast->Kind = EMarsPropKind::FloodlightMast;
			Mast->bCollision = true;
			Mast->FinishSpawning(MastXf);
			Track(Mast);
		}
		if (APointLight* Flood = World->SpawnActor<APointLight>(FVector(MastPos.X, MastPos.Y, 760.0f) - Out * 200.0f, FRotator::ZeroRotator))
		{
			Flood->PointLightComponent->SetIntensityUnits(ELightUnits::Lumens);
			Flood->PointLightComponent->SetIntensity(30000.0f);
			Flood->PointLightComponent->SetAttenuationRadius(4500.0f);
			Flood->PointLightComponent->SetLightColor(FLinearColor(1.0f, 0.9f, 0.75f));
			Flood->PointLightComponent->SetCastShadows(false);
			Track(Flood);
		}
	}
	// Solar field beyond the far side of the ring.
	for (int32 row = 0; row < 2; ++row)
	{
		for (int32 k = 0; k < 5; ++k)
		{
			const FVector P = Origin + FVector(-W * 0.5f + 200.0f + k * 720.0f, H * 0.5f + J * 0.5f + 1500.0f + row * 800.0f, 0.0f);
			const FTransform Xf(FRotator(0.0f, 90.0f, 0.0f), FVector(P.X, P.Y, 0.0f));
			if (AMarsPropBuilder* Wing = World->SpawnActorDeferred<AMarsPropBuilder>(AMarsPropBuilder::StaticClass(), Xf, this))
			{
				Wing->Kind = EMarsPropKind::SolarArrayWing;
				Wing->bCollision = true;
				Wing->FinishSpawning(Xf);
				Track(Wing);
			}
		}
	}

	// ---- Wayfinding: glowing wall arrows toward the key sectors on every ring segment ----
	{
		TArray<int32> Idx;
		TArray<FString> Names;
		TArray<FLinearColor> Colors;
		auto AddTarget = [&](TFunctionRef<bool(const FPlan&)> Pred, const TCHAR* Name, const FLinearColor& Color)
		{
			for (int32 i = 0; i < Ring.Num(); ++i)
			{
				if (Pred(Ring[i]))
				{
					Idx.Add(i);
					Names.Add(Name);
					Colors.Add(Color);
					return;
				}
			}
		};
		AddTarget([](const FPlan& P) { return P.bJunction && P.bFront && P.JunctionIndex == 0; }, TEXT("AIRLOCK / VEHICLE BAY"), FLinearColor(1.0f, 0.55f, 0.12f));
		AddTarget([](const FPlan& P) { return P.Type == EMarsModuleType::MedicalBay; }, TEXT("MED-BAY"), FLinearColor(0.75f, 0.95f, 1.0f));
		AddTarget([](const FPlan& P) { return P.Type == EMarsModuleType::CrewQuarters; }, TEXT("CREW QUARTERS"), FLinearColor(1.0f, 0.72f, 0.45f));
		AddTarget([](const FPlan& P) { return P.Type == EMarsModuleType::StorageCommRelay; }, TEXT("ENGINEERING / COMM"), FLinearColor(0.9f, 0.25f, 1.0f));
		PlaceNavigationArrows(RingModules, Idx, Names, Colors);
	}

	if (bHasDuct)
	{
		AMarsBaseModule* DuctModule = SpawnModule(Duct);
		PopulateModule(DuctModule, true);
		SpawnVentHatches(DuctModule);
	}

	UE_LOG(LogMarsSurvival, Log, TEXT("Ares-IV generated: %d actors, ring %.0f x %.0f m, maintenance duct: %s"),
		GeneratedActors.Num(), W / 100.0f, H / 100.0f, bHasDuct ? TEXT("yes") : TEXT("no"));
}

// ----------------------------------------------------------------------------
// Sector dressing, lockers, recon pad
// ----------------------------------------------------------------------------

AActor* AMarsStationGenerator::SpawnPropTinted(uint8 PropKind, AMarsBaseModule* Module, const FVector& LocalPos, const FRotator& LocalRot, const FLinearColor& Tint, const FVector& Extent, bool bCollision)
{
	if (!Module)
	{
		return nullptr;
	}
	const FTransform World = FTransform(LocalRot, LocalPos) * Module->GetActorTransform();
	AMarsPropBuilder* Prop = GetWorld()->SpawnActorDeferred<AMarsPropBuilder>(AMarsPropBuilder::StaticClass(), World, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (Prop)
	{
		Prop->Kind = static_cast<EMarsPropKind>(PropKind);
		Prop->bCollision = bCollision;
		Prop->Tint = Tint;
		Prop->Extent = Extent;
		Prop->FinishSpawning(World);
		Track(Prop);
	}
	return Prop;
}

AActor* AMarsStationGenerator::SpawnLocker(AMarsBaseModule* Module, float LocalX, int32 WallSide, uint8 PropKind, const FString& Name, const TArray<FMarsInventorySlot>& Contents, FName Tag)
{
	if (!Module)
	{
		return nullptr;
	}
	// Dodge side doorways.
	const bool bDoor = WallSide < 0 ? (Module->bLeftDoorway || Module->bLeftWindow) : Module->bRightDoorway;
	const float DoorX = WallSide < 0 ? Module->LeftDoorwayOffset : Module->RightDoorwayOffset;
	if (bDoor && FMath::Abs(LocalX - DoorX) < 190.0f)
	{
		LocalX = DoorX + (LocalX >= DoorX ? 200.0f : -200.0f);
		LocalX = FMath::Clamp(LocalX, -Module->RoomSize.X * 0.5f + 80.0f, Module->RoomSize.X * 0.5f - 80.0f);
	}
	const EMarsPropKind Kind = static_cast<EMarsPropKind>(PropKind);
	const float Depth = Kind == EMarsPropKind::CargoRack ? 70.0f : Kind == EMarsPropKind::MedCabinet ? 40.0f : 50.0f;
	const float Y = WallSide * (Module->RoomSize.Y * 0.5f - Depth * 0.5f - 6.0f);
	const FTransform World = FTransform(FRotator(0.0f, WallSide < 0 ? 90.0f : -90.0f, 0.0f), FVector(LocalX, Y, 0.0f)) * Module->GetActorTransform();
	AMarsStorageLocker* Locker = GetWorld()->SpawnActorDeferred<AMarsStorageLocker>(AMarsStorageLocker::StaticClass(), World, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (Locker)
	{
		Locker->TargetModule = Module;
		Locker->PropKind = Kind;
		Locker->StationName = Name;
		Locker->Contents = Contents;
		if (Tag != NAME_None)
		{
			Locker->Tags.Add(Tag);
		}
		Locker->FinishSpawning(World);
		Track(Locker);
	}
	return Locker;
}

void AMarsStationGenerator::DecorateSector(AMarsBaseModule* M)
{
	if (!M)
	{
		return;
	}
	const float L = M->RoomSize.X, W = M->RoomSize.Y, H = M->RoomSize.Z;
	const FLinearColor C = M->SectorColor;
	const EMarsModuleType T = M->ModuleType;
	const bool bIndustrial = T == EMarsModuleType::AirlockDecon || T == EMarsModuleType::EvaPrep || T == EMarsModuleType::StorageCommRelay;
	const bool bMed = T == EMarsModuleType::MedicalBay;
	const bool bJunction = L <= JunctionSize + 1.0f && W <= JunctionSize + 1.0f;
	const float Chamfer = H > 400.0f ? 60.0f : 42.0f;

	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		const FRotator Face(0.0f, Side < 0 ? 0.0f : 180.0f, 0.0f); // prop +Y faces the room
		const float WallY = Side * (W * 0.5f - 3.0f);
		const bool bDoor = Side < 0 ? (M->bLeftDoorway || M->bLeftWindow) : M->bRightDoorway;

		// Angled gunmetal panel where wall meets ceiling, carrying the sector light strip (reference profile).
		// Broken around ceiling openings: a trim strip must not bridge a stair well.
		for (const FVector2D& Span : ClearSpans(M, -(L - 4.0f) * 0.5f, (L - 4.0f) * 0.5f, Side * (W * 0.5f - Chamfer * 0.5f), Chamfer * 0.5f))
		{
			SpawnPropTinted(K(EMarsPropKind::CeilingChamfer), M, FVector((Span.X + Span.Y) * 0.5f, Side * (W * 0.5f), H), Face, C, FVector(Span.Y - Span.X, Chamfer, 10.0f));
		}

		// Wall cladding where the wall is solid: padded white in the Med-Bay, recessed modular panels elsewhere.
		if (!bDoor && !bJunction)
		{
			SpawnPropTinted(K(bMed ? EMarsPropKind::PaddedPanels : EMarsPropKind::WallPanels), M, FVector(0.0f, WallY - Side * 2.0f, 0.0f), Face, C,
				FVector(L - 80.0f, 4.0f, FMath::Min(H - Chamfer - 30.0f, 230.0f)));
		}
		// Utility boxes high on the wall, clear of lockers and screens.
		if (!bMed)
		{
			for (int32 k = -1; k <= 1; k += 2)
			{
				const float X = k * (L * 0.5f - 45.0f);
				const float DoorX = Side < 0 ? M->LeftDoorwayOffset : M->RightDoorwayOffset;
				if ((bDoor && FMath::Abs(X - DoorX) < 160.0f) || IsKeptClear(M, FVector2D(X, WallY - Side * 5.0f), FVector2D(16.0f, 6.0f)))
				{
					continue;
				}
				SpawnPropTinted(K(EMarsPropKind::CircuitBox), M, FVector(X, WallY - Side * 1.0f, H - Chamfer - 60.0f), Face, C, FVector(1.0f));
			}
		}
		if (bIndustrial)
		{
			SpawnPropTinted(K(EMarsPropKind::HazardStripe), M, FVector(0.0f, WallY - Side * 6.0f, 22.0f), Face, C, FVector(L - 60.0f, 2.0f, 22.0f));
		}
	}

	// Ceiling: recessed octagonal lights; cable bundle tucked against the ceiling.
	const int32 Lights = L > 700.0f ? 3 : 1;
	TArray<FVector2D> LightsAt;
	for (int32 i = 0; i < Lights; ++i)
	{
		const float X = Lights == 1 ? 0.0f : (-L * 0.33f + i * L * 0.33f);
		// A light fixture never hangs half over a ceiling opening: slide it across the room, or leave it out.
		for (const float Y : { 0.0f, W * 0.25f, -W * 0.25f })
		{
			if (!IsKeptClear(M, FVector2D(X, Y), FVector2D(72.0f, 72.0f)))
			{
				SpawnPropTinted(K(EMarsPropKind::CeilingLight), M, FVector(X, Y, H), FRotator::ZeroRotator, C, FVector(1.0f));
				LightsAt.Add(FVector2D(X, Y));
				break;
			}
		}
	}
	// The cable bundle runs along whichever side of the ceiling has no light on it (a light slid sideways to dodge a
	// stair well used to end up with the cables threaded straight through it); any light still in the way splits it.
	auto LightsOnLine = [&LightsAt](float Y)
	{
		TArray<float> Xs;
		for (const FVector2D& Lt : LightsAt)
		{
			if (FMath::Abs(Lt.Y - Y) < 95.0f)
			{
				Xs.Add(Lt.X);
			}
		}
		return Xs;
	};
	const float CableY = LightsOnLine(W * 0.22f).Num() <= LightsOnLine(-W * 0.22f).Num() ? W * 0.22f : -W * 0.22f;
	TArray<FVector2D> CableSpans = ClearSpans(M, -(L - 140.0f) * 0.5f, (L - 140.0f) * 0.5f, CableY, 20.0f);
	for (const float LX : LightsOnLine(CableY))
	{
		TArray<FVector2D> Cut;
		for (const FVector2D& Span : CableSpans)
		{
			if (Span.X < LX - 85.0f) { Cut.Add(FVector2D(Span.X, FMath::Min(Span.Y, LX - 85.0f))); }
			if (Span.Y > LX + 85.0f) { Cut.Add(FVector2D(FMath::Max(Span.X, LX + 85.0f), Span.Y)); }
		}
		CableSpans = Cut;
	}
	for (const FVector2D& Span : CableSpans)
	{
		if (Span.Y - Span.X >= 30.0f)
		{
			SpawnPropTinted(K(EMarsPropKind::CableBundle), M, FVector((Span.X + Span.Y) * 0.5f, CableY, H - 12.0f), FRotator::ZeroRotator, C, FVector(Span.Y - Span.X, 30.0f, 30.0f));
		}
	}

	// Floor: diamond-plate walkway down the middle (not in the padded, tiled Med-Bay), cut short at a floor opening.
	if (!bMed)
	{
		const float RunW = FMath::Min(W * 0.4f, 140.0f);
		for (const FVector2D& Span : ClearSpans(M, -(L - 20.0f) * 0.5f, (L - 20.0f) * 0.5f, 0.0f, RunW * 0.5f))
		{
			SpawnPropTinted(K(EMarsPropKind::FloorRunner), M, FVector((Span.X + Span.Y) * 0.5f, 0.0f, 0.0f), FRotator::ZeroRotator, C, FVector(Span.Y - Span.X, RunW, 2.0f));
		}
	}
	if ((bIndustrial || T == EMarsModuleType::RingCorridor) && WallSpotFree(M, L * 0.25f, -1, 140.0f) && !IsKeptClear(M, FVector2D(L * 0.25f, -W * 0.5f + 20.0f), FVector2D(30.0f, 20.0f)))
	{
		SpawnPropTinted(K(EMarsPropKind::SteamVent), M, FVector(L * 0.25f, -W * 0.5f + 4.0f, 60.0f), FRotator(0.0f, 90.0f, 0.0f), C, FVector(100.0f));
	}
}

void AMarsStationGenerator::SpawnReconPad(AMarsBaseModule* Airlock)
{
	if (!Airlock)
	{
		return;
	}
	UWorld* World = GetWorld();
	// Vehicle bay beside the airlock exit, away from the intro shuttle's pad (which is on the viewport side).
	const FTransform PadXf = FTransform(FVector(Airlock->RoomSize.X * 0.5f + 1900.0f, 2400.0f, 0.0f)) * Airlock->GetActorTransform();
	FVector PadPos = PadXf.GetLocation();
	PadPos.Z = 0.0f;
	ReconPadLocation = PadPos;
	const FTransform PadWorld(FRotator(0.0f, Airlock->GetActorRotation().Yaw, 0.0f), PadPos);
	if (AMarsPropBuilder* Pad = World->SpawnActorDeferred<AMarsPropBuilder>(AMarsPropBuilder::StaticClass(), PadWorld, this))
	{
		Pad->Kind = EMarsPropKind::VehicleBay;
		Pad->bCollision = true;
		Pad->FinishSpawning(PadWorld);
		Track(Pad);
	}
	// RV-1 parked nose-out on the bay.
	const FTransform RoverXf(FRotator(0.0f, Airlock->GetActorRotation().Yaw, 0.0f), PadPos + FVector(0.0f, 0.0f, 200.0f));
	if (AMarsTrackedRover* Rover = World->SpawnActorDeferred<AMarsTrackedRover>(AMarsTrackedRover::StaticClass(), RoverXf, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
	{
		Rover->DockLocation = PadPos;
		Rover->FinishSpawning(RoverXf);
		Track(Rover);
	}
	// Exterior stencil.
	if (ATextRenderActor* Sign = World->SpawnActor<ATextRenderActor>(PadPos + FVector(0.0f, 0.0f, 40.0f) + PadWorld.GetRotation().GetRightVector() * 900.0f, FRotator(0.0f, PadWorld.Rotator().Yaw - 90.0f, 0.0f)))
	{
		Sign->GetTextRender()->SetText(FText::FromString(TEXT("VEHICLE BAY  //  RV-1 MULE")));
		Sign->GetTextRender()->SetHorizontalAlignment(EHTA_Center);
		Sign->GetTextRender()->SetWorldSize(60.0f);
		Sign->GetTextRender()->SetTextRenderColor(FColor(255, 176, 48));
		Track(Sign);
	}
	// RV-1 service terminal on the other side of the pad, facing it.
	{
		const FVector TermPos = PadPos - PadWorld.GetRotation().GetRightVector() * 720.0f + PadWorld.GetRotation().GetForwardVector() * 150.0f;
		const FTransform TermXf(FRotator(0.0f, (PadPos - TermPos).Rotation().Yaw, 0.0f), TermPos);
		if (AMarsRoverServiceTerminal* Term = World->SpawnActorDeferred<AMarsRoverServiceTerminal>(AMarsRoverServiceTerminal::StaticClass(), TermXf, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
		{
			Term->FinishSpawning(TermXf);
			Track(Term);
		}
	}
}

void AMarsStationGenerator::PlaceNavigationArrows(const TArray<AMarsBaseModule*>& RingModules, const TArray<int32>& TargetIdx, const TArray<FString>& TargetNames, const TArray<FLinearColor>& TargetColors)
{
	// Airport-style destination boards mounted flat on the end wall ABOVE each ring doorway:
	// "^ MED-BAY" means "through this door". Nothing on the side walls (pipes, lockers, screens live there).
	UWorld* World = GetWorld();
	const int32 N = RingModules.Num();
	for (int32 i = 0; i < N; ++i)
	{
		AMarsBaseModule* M = RingModules[i];
		if (!M || M->RoomSize.X < 300.0f)
		{
			continue;
		}
		const float L = M->RoomSize.X, H = M->RoomSize.Z;
		const float DoorTop = M->DoorwaySize.Y;
		const float Space = H - DoorTop;
		if (Space < 40.0f)
		{
			continue;
		}
		for (int32 End = -1; End <= 1; End += 2)
		{
			if ((End > 0 && !M->bFrontDoorway) || (End < 0 && !M->bBackDoorway))
			{
				continue;
			}
			TArray<int32> Rows;
			for (int32 t = 0; t < TargetIdx.Num(); ++t)
			{
				const int32 Goal = TargetIdx[t];
				if (Goal == i)
				{
					continue;
				}
				const int32 Fwd = (Goal - i + N) % N;
				const int32 Back = (i - Goal + N) % N;
				if ((Fwd <= Back) == (End > 0))
				{
					Rows.Add(t);
				}
			}
			if (Rows.Num() == 0)
			{
				continue;
			}
			// Board frame: wall plane at X = End * (L/2 - 2), facing back into the room.
			const float RowH = FMath::Min(14.0f, (Space - 14.0f) / Rows.Num());
			const float BoardH = RowH * Rows.Num() + 8.0f;
			const float BoardW = 210.0f;
			const float CenterZ = DoorTop + 6.0f + BoardH * 0.5f;
			const float WallX = End * (L * 0.5f - 2.0f);
			const float FaceYaw = End > 0 ? 90.0f : -90.0f;    // prop +Y -> into the room
			const FVector Right = End > 0 ? FVector(0, 1, 0) : FVector(0, -1, 0); // viewer's right on this wall
			SpawnPropTinted(K(EMarsPropKind::NavSignPanel), M, FVector(WallX, 0.0f, CenterZ), FRotator(0.0f, FaceYaw, 0.0f), M->SectorColor, FVector(BoardW, 2.0f, BoardH));
			for (int32 r = 0; r < Rows.Num(); ++r)
			{
				const int32 t = Rows[r];
				const float Z = CenterZ + BoardH * 0.5f - 4.0f - RowH * (r + 0.5f);
				const FVector ChevronPos = FVector(WallX - End * 2.5f, 0.0f, Z) + Right * (-BoardW * 0.5f + 14.0f);
				SpawnPropTinted(K(EMarsPropKind::NavChevronUp), M, ChevronPos, FRotator(0.0f, FaceYaw, 0.0f), TargetColors[t], FVector(1.0f));
				const FVector LabelLocal = FVector(WallX - End * 4.0f, 0.0f, Z - RowH * 0.32f) + Right * (-BoardW * 0.5f + 28.0f);
				const FTransform LabelXf = FTransform(FRotator(0.0f, End > 0 ? 180.0f : 0.0f, 0.0f), LabelLocal) * M->GetActorTransform();
				if (ATextRenderActor* Label = World->SpawnActor<ATextRenderActor>(LabelXf.GetLocation(), LabelXf.Rotator()))
				{
					Label->GetTextRender()->SetText(FText::FromString(TargetNames[t]));
					Label->GetTextRender()->SetHorizontalAlignment(EHTA_Left);
					Label->GetTextRender()->SetVerticalAlignment(EVRTA_TextBottom);
					Label->GetTextRender()->SetWorldSize(RowH * 0.75f);
					Label->GetTextRender()->SetTextRenderColor(TargetColors[t].ToFColor(true));
					Track(Label);
				}
			}
		}
	}
}

// ----------------------------------------------------------------------------
// Floor 2: the upper deck over side D
// ----------------------------------------------------------------------------

void AMarsStationGenerator::PlanUpperDeckLinks(TArray<FPlan>& Ring)
{
	UnderUpperDeck.Reset();
	KeepClear.Reset();
	for (FPlan& P : Ring)
	{
		if (P.bJunction && P.JunctionIndex == 3)
		{
			// J-4 (north-west corner): the stairwell opens off its north wall, the vent chute off its west wall.
			P.bLeft = true;
			P.LeftOffset = 0.0f;
			P.LeftSign = TEXT("STAIRWELL S-1  /  UPPER DECK");
			P.bFront = true;
			P.FrontDoorSize = FVector2D(110.0f, 120.0f);
			P.FrontSign = TEXT("VENT CHUTE V-2  (LADDER UP)");
		}
	}
}

void AMarsStationGenerator::BuildUpperDeck(const TArray<FPlan>& Ring, const TArray<AMarsBaseModule*>& RingModules)
{
	int32 IdxCQ = INDEX_NONE, IdxJ1 = INDEX_NONE, IdxJ4 = INDEX_NONE;
	for (int32 i = 0; i < Ring.Num(); ++i)
	{
		if (Ring[i].Type == EMarsModuleType::CrewQuarters) { IdxCQ = i; }
		if (Ring[i].bJunction && Ring[i].JunctionIndex == 0) { IdxJ1 = i; }
		if (Ring[i].bJunction && Ring[i].JunctionIndex == 3) { IdxJ4 = i; }
	}
	if (!RingModules.IsValidIndex(IdxCQ) || !RingModules.IsValidIndex(IdxJ1) || !RingModules.IsValidIndex(IdxJ4))
	{
		return;
	}
	UWorld* World = GetWorld();
	const FPlan& CQ = Ring[IdxCQ];
	const FPlan& J1 = Ring[IdxJ1];
	const FPlan& J4 = Ring[IdxJ4];
	UnderUpperDeck.Add(RingModules[IdxCQ]);
	UnderUpperDeck.Add(RingModules[IdxJ1]);
	UnderUpperDeck.Add(RingModules[IdxJ4]);

	const float T = WallT;
	const float DeckH = 340.0f;
	const FVector DeckUp(0.0f, 0.0f, CQ.Size.Z + 2.0f * T);       // Floor 2 floors sit on the Floor 1 roofs
	const float Yaw = CQ.Yaw;                                  // local +X runs from J-4 toward J-1
	const FVector Xd = DirFromYaw(Yaw);
	const FVector Yd = DirFromYaw(Yaw + 90.0f);                // toward the courtyard
	const float RoomL = (CQ.Size.X - 2.0f * T) * 0.5f;        // two rooms over the crew quarters

	auto DeckRoom = [&](EMarsModuleType Type, const FVector& Center, const FVector& Size, const TCHAR* Label)
	{
		FPlan P;
		P.Class = AMarsBaseModule::StaticClass();
		P.Type = Type;
		P.Size = Size;
		P.Label = Label;
		P.Center = Center + DeckUp;
		P.Yaw = Yaw;
		return P;
	};
	FPlan Dome2 = DeckRoom(EMarsModuleType::UpperBioDome, J4.Center, FVector(J4.Size.X, J4.Size.Y, DeckH), TEXT("[SEC-08] UPPER BIO-DOME"));
	Dome2.bGlassCeiling = true;
	Dome2.bLeft = true;
	Dome2.LeftOffset = 120.0f;
	Dome2.SideDoorSize = FVector2D(110.0f, 120.0f);
	Dome2.BackSign = TEXT("< STAIRWELL S-1  /  DOWN TO THE RING");
	Dome2.FrontSign = TEXT("CREW LOUNGE  >");
	Dome2.LeftSign = TEXT("VENT CHUTE V-2");
	FPlan LoungePlan = DeckRoom(EMarsModuleType::CrewLounge, CQ.Center - Xd * (RoomL * 0.5f + T), FVector(RoomL, CQ.Size.Y, DeckH), TEXT("[SEC-09] CREW LOUNGE"));
	LoungePlan.bLeftWindow = true;
	LoungePlan.WindowSize = FVector(220.0f, 110.0f, 100.0f);
	LoungePlan.BackSign = TEXT("< UPPER BIO-DOME");
	LoungePlan.FrontSign = TEXT("A.R.I.A. CORE  >");
	FPlan CorePlan = DeckRoom(EMarsModuleType::AriaCore, CQ.Center + Xd * (RoomL * 0.5f + T), FVector(RoomL, CQ.Size.Y, DeckH), TEXT("[SEC-10] A.R.I.A. CORE"));
	CorePlan.BackSign = TEXT("< CREW LOUNGE");
	CorePlan.FrontSign = TEXT("OBSERVATION DECK  >");
	FPlan ObsPlan = DeckRoom(EMarsModuleType::ObservationDeck, J1.Center, FVector(J1.Size.X, J1.Size.Y, DeckH), TEXT("[SEC-11] OBSERVATION DECK"));
	ObsPlan.bFront = false;
	ObsPlan.bFrontWindow = true;
	ObsPlan.bLeftWindow = true;
	ObsPlan.WindowSize = FVector(400.0f, 200.0f, 70.0f);
	ObsPlan.BackSign = TEXT("< A.R.I.A. CORE");

	// Stair tower north of J-4: the flight rises north through an opening in the slab between the two floors.
	const FVector NorthDir = -Xd;
	const FVector StairCenter = J4.Center + NorthDir * (J4.Size.X * 0.5f + 2.0f * T + 380.0f);
	// The flight starts 1.5 m in from the doorway (an entry vestibule: walk in, turn, climb - the first post and the
	// handrail ends used to sit in the doorway's path) and runs 4.7 m to a 1.3 m landing at the far end.
	const float StairFootX = -230.0f, StairRun = 470.0f, StairY = -85.0f, StairWidth = 130.0f;
	// The slab opening starts where a climber's head would reach the Floor 1 ceiling (with margin) and ends just
	// past the top step; it covers both handrails.
	const float WellFrom = -90.0f, WellTo = StairFootX + StairRun + 5.0f;
	const FVector4 StairWell((WellFrom + WellTo) * 0.5f, StairY, WellTo - WellFrom, 140.0f);
	FPlan StairLo;
	StairLo.Class = AMarsBaseModule::StaticClass();
	StairLo.Type = EMarsModuleType::Stairwell;
	StairLo.Size = FVector(760.0f, 320.0f, CQ.Size.Z);
	StairLo.Label = TEXT("[S-1] STAIRWELL");
	StairLo.Center = StairCenter;
	StairLo.Yaw = Yaw + 180.0f;
	StairLo.bFront = false;
	StairLo.bCeilingOpening = true;
	StairLo.CeilingOpening = StairWell;
	StairLo.BackSign = TEXT("< JUNCTION J-4  /  RING");
	FPlan StairHi = StairLo;
	StairHi.Size.Z = DeckH;
	StairHi.Label = TEXT("[S-1] UPPER LANDING");
	StairHi.Center = StairCenter + DeckUp;
	StairHi.bCeilingOpening = false;
	StairHi.bFloorOpening = true;
	StairHi.FloorOpening = StairWell;
	StairHi.bFrontWindow = true;
	StairHi.WindowSize = FVector(200.0f, 120.0f, 95.0f);
	StairHi.BackSign = TEXT("< UPPER BIO-DOME  /  UPPER DECK");

	// Ladder chute west of J-4: a small vent door at the bottom, a caged ladder, a vent door into the dome at the top.
	const FVector WestDir = -Yd;
	const FVector ChuteLo = J4.Center + WestDir * (J4.Size.X * 0.5f + 2.0f * T + 70.0f);
	FPlan Chute1;
	Chute1.Class = AMarsBaseModule::StaticClass();
	Chute1.Type = EMarsModuleType::RingCorridor;
	Chute1.Size = FVector(140.0f, 140.0f, CQ.Size.Z);
	Chute1.Label = TEXT("VENT CHUTE V-2");
	Chute1.Center = ChuteLo;
	Chute1.Yaw = Yaw;
	Chute1.bFront = false;
	Chute1.bBack = false;
	Chute1.bRight = true;
	Chute1.RightOffset = 0.0f;
	Chute1.RightDoorSize = FVector2D(110.0f, 120.0f);
	Chute1.bCeilingOpening = true;
	Chute1.CeilingOpening = FVector4(-20.0f, 0.0f, 120.0f, 112.0f);   // wider than a suited climber
	Chute1.bDuct = true;
	FPlan Chute2 = Chute1;
	Chute2.Size = FVector(260.0f, 140.0f, DeckH);
	Chute2.Label = TEXT("VENT CHUTE V-2 (UPPER)");
	Chute2.Center = ChuteLo + Xd * 60.0f + DeckUp;
	Chute2.RightOffset = 60.0f;
	Chute2.bCeilingOpening = false;
	Chute2.bFloorOpening = true;
	Chute2.FloorOpening = FVector4(-80.0f, 0.0f, 120.0f, 112.0f);

	AMarsBaseModule* MDome = SpawnModule(Dome2);
	AMarsBaseModule* MLounge = SpawnModule(LoungePlan);
	AMarsBaseModule* MCore = SpawnModule(CorePlan);
	AMarsBaseModule* MObs = SpawnModule(ObsPlan);
	AMarsBaseModule* MStairLo = SpawnModule(StairLo);
	AMarsBaseModule* MStairHi = SpawnModule(StairHi);
	AMarsBaseModule* MChuteLo = SpawnModule(Chute1);
	AMarsBaseModule* MChuteHi = SpawnModule(Chute2);
	if (!MDome || !MLounge || !MCore || !MObs || !MStairLo || !MStairHi || !MChuteLo || !MChuteHi)
	{
		return;
	}
	// The flight and its rails are off limits to the wall / ceiling detail pass (the slab openings are automatic).
	KeepClear.FindOrAdd(MStairLo).Add(FBox2D(FVector2D(StairFootX - 20.0f, StairY - StairWidth * 0.5f), FVector2D(StairFootX + StairRun + 15.0f, StairY + StairWidth * 0.5f + 10.0f)));
	KeepClear.FindOrAdd(MStairHi).Add(FBox2D(FVector2D(WellFrom - 10.0f, StairY - StairWidth * 0.5f), FVector2D(WellTo + 10.0f, StairY + 80.0f)));   // rails round the well
	for (AMarsBaseModule* M : { MDome, MLounge, MCore, MObs, MStairLo, MStairHi })
	{
		AddDetail(M, false);
	}

	// Bulkhead doors on every back doorway of the deck and the stairwell.
	for (AMarsBaseModule* M : { MLounge, MCore, MObs, MStairLo, MStairHi })
	{
		const FTransform DoorXf = FTransform(FVector(-M->RoomSize.X * 0.5f - M->WallThickness * 0.5f, 0.0f, 0.0f)) * M->GetActorTransform();
		if (AMarsBulkheadDoor* Door = World->SpawnActorDeferred<AMarsBulkheadDoor>(AMarsBulkheadDoor::StaticClass(), DoorXf, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
		{
			Door->DoorSize = M->DoorwaySize;
			Door->Compartment = M;
			Door->Accent = M->SectorColor;
			Door->FinishSpawning(DoorXf);
			Track(Door);
		}
	}

	auto SpawnHere = [&](UClass* Class, AMarsBaseModule* M, const FVector& LocalPos, float LocalYaw, TFunctionRef<void(AActor*)> Setup) -> AActor*
	{
		const FTransform Xf = FTransform(FRotator(0.0f, LocalYaw, 0.0f), LocalPos) * M->GetActorTransform();
		AActor* A = World->SpawnActorDeferred<AActor>(Class, Xf, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (A)
		{
			Setup(A);
			A->FinishSpawning(Xf);
			Track(A);
		}
		return A;
	};

	// ---- Stairwell: the flight, the guard rail round the well, a window at the landing.
	SpawnPropTinted(K(EMarsPropKind::Staircase), MStairLo, FVector(StairFootX, StairY, 0.0f), FRotator::ZeroRotator, FLinearColor::White, FVector(StairRun, StairWidth, DeckUp.Z), true);
	SpawnPropTinted(K(EMarsPropKind::WellRailing), MStairHi, FVector(StairWell.X, StairWell.Y, 0.0f), FRotator::ZeroRotator, FLinearColor(1.0f, 1.0f, 0.0f), FVector(StairWell.Z, StairWell.W, 1.0f), true);
	SpawnPropTinted(K(EMarsPropKind::ViewportFrame), MStairHi, FVector(MStairHi->RoomSize.X * 0.5f, 0.0f, 95.0f), FRotator(0.0f, 180.0f, 0.0f), FLinearColor::White, FVector(200.0f, 1.0f, 120.0f), false);
	SpawnProp(K(EMarsPropKind::CircuitBox), MStairLo, 260.0f, +1, 10.0f);

	// ---- Vent chute: caged ladder on the back wall, a vent hatch at each end (buttons on both sides, no ambush).
	SpawnHere(AMarsLadder::StaticClass(), MChuteLo, FVector(-MChuteLo->RoomSize.X * 0.5f + 12.0f, 0.0f, 0.0f), 0.0f, [&](AActor* A)
	{
		CastChecked<AMarsLadder>(A)->ClimbHeight = DeckUp.Z;
	});
	for (AMarsBaseModule* Chute : { MChuteLo, MChuteHi })
	{
		const float AtX = Chute == MChuteLo ? 0.0f : 60.0f;
		SpawnHere(AMarsVentHatch::StaticClass(), Chute, FVector(AtX, Chute->RoomSize.Y * 0.5f + T * 0.5f, 0.0f), -90.0f, [&](AActor* A)
		{
			AMarsVentHatch* Hatch = CastChecked<AMarsVentHatch>(A);
			Hatch->Opening = FVector2D(110.0f, 120.0f);
			Hatch->InnerDepth = T * 0.5f;
			Hatch->OuterDepth = T * 1.5f;
			Hatch->ShaftHalfWidth = 70.0f;
			Hatch->ShaftLength = Chute->RoomSize.Y;
			Hatch->Shaft = Chute;
			Hatch->bAmbushes = false;
			Hatch->bFan = false;
			Hatch->Label = Chute == MChuteLo ? TEXT("V-2 RING") : TEXT("V-2 DOME");
		});
	}

	// ---- Upper Bio-Dome: oxygen garden under the glass, beds and troughs, the can on its hook.
	{
		AMarsBaseModule* M = MDome;
		const float HW = M->RoomSize.Y * 0.5f;
		SpawnStation(AMarsOxygenGarden::StaticClass(), M, 0.0f, +1);
		const uint8 Trough = static_cast<uint8>(EMarsPlanterStyle::Trough);
		SpawnPlanter(M, FVector(-150.0f, -(HW - 34.0f), 0.0f), 0.0f, Trough, static_cast<uint8>(EMarsFlora::Zinnia), static_cast<uint8>(EMarsFlora::Marigold),
			FVector(150.0f, 44.0f, 52.0f), 1.2f, FLinearColor(0.86f, 0.86f, 0.84f));
		SpawnPlanter(M, FVector(-170.0f, HW - 34.0f, 0.0f), 0.0f, Trough, static_cast<uint8>(EMarsFlora::Nasturtium), static_cast<uint8>(EMarsFlora::Zinnia),
			FVector(150.0f, 44.0f, 52.0f), 1.2f, FLinearColor(0.86f, 0.86f, 0.84f));
		SpawnPlanter(M, FVector(-20.0f, -40.0f, 0.0f), 0.0f, static_cast<uint8>(EMarsPlanterStyle::RaisedBed), static_cast<uint8>(EMarsFlora::Sunflower),
			static_cast<uint8>(EMarsFlora::Wheat), FVector(190.0f, 90.0f, 42.0f), 1.0f, FLinearColor(0.42f, 0.36f, 0.3f));
		SpawnPlanter(M, FVector(195.0f, HW - 60.0f, 0.0f), 0.0f, static_cast<uint8>(EMarsPlanterStyle::Pot), static_cast<uint8>(EMarsFlora::Fern),
			static_cast<uint8>(EMarsFlora::Fern), FVector(46.0f, 46.0f, 40.0f), 1.1f, FLinearColor(0.62f, 0.3f, 0.18f));
		SpawnPlanter(M, FVector(-215.0f, -165.0f, 0.0f), 0.0f, static_cast<uint8>(EMarsPlanterStyle::Pot), static_cast<uint8>(EMarsFlora::Basil),   // in the corner, not the doorway
			static_cast<uint8>(EMarsFlora::Basil), FVector(40.0f, 40.0f, 34.0f), 1.0f, FLinearColor(0.86f, 0.86f, 0.84f));
		SpawnHere(AMarsWateringCan::StaticClass(), M, FVector(70.0f, HW - 70.0f, 0.0f), 200.0f, [](AActor*) {});
		SpawnPropTinted(K(EMarsPropKind::GeodesicDome), M, FVector(0.0f, 0.0f, M->RoomSize.Z + T), FRotator::ZeroRotator, M->SectorColor,
			FVector(FMath::Min(M->RoomSize.X, M->RoomSize.Y) * 0.46f, 1.0f, 1.0f), true);
	}

	// ---- Crew lounge: couch under the window, Okafor's bunk and locker, her log terminal, an orchid.
	{
		AMarsBaseModule* M = MLounge;
		const float HL = M->RoomSize.X * 0.5f, HW = M->RoomSize.Y * 0.5f;
		SpawnPropAt(K(EMarsPropKind::LoungeSet), M, FVector(-10.0f, -HW + 82.0f, 0.0f), FRotator(0.0f, 90.0f, 0.0f), 1.0f, true);
		SpawnStationAt(AMarsBunkStation::StaticClass(), M, FVector(-95.0f, HW - 58.0f, 0.0f), 180.0f);
		SpawnLocker(M, 150.0f, +1, K(EMarsPropKind::WallLocker), TEXT("OKAFOR'S LOCKER"), { { EMarsItemType::FoodRation, 1 }, { EMarsItemType::WaterPouch, 2 }, { EMarsItemType::IodinePills, 1 } });
		SpawnStation(AMarsCrewLogTerminal::StaticClass(), M, 185.0f, -1);
		SpawnPlanter(M, FVector(-HL + 40.0f, -HW + 40.0f, 0.0f), 0.0f, static_cast<uint8>(EMarsPlanterStyle::Pot), static_cast<uint8>(EMarsFlora::Orchid),
			static_cast<uint8>(EMarsFlora::Orchid), FVector(34.0f, 34.0f, 30.0f), 1.0f, FLinearColor(0.9f, 0.9f, 0.88f));
		SpawnPropTinted(K(EMarsPropKind::ViewportFrame), M, FVector(0.0f, -HW, 100.0f), FRotator(0.0f, 90.0f, 0.0f), FLinearColor::White, FVector(220.0f, 1.0f, 110.0f), false);
	}

	// ---- A.R.I.A. core: the column (off the walkway), server racks on the west wall, the roof hatch.
	AMarsRoofHatch* InnerHatch = nullptr;
	{
		AMarsBaseModule* M = MCore;
		SpawnStationAt(AMarsAriaCore::StaticClass(), M, FVector(0.0f, 150.0f, 0.0f), 0.0f);
		for (const float X : { -150.0f, 0.0f, 150.0f })
		{
			SpawnProp(K(EMarsPropKind::ServerRack), M, X, -1, 40.0f);
		}
		// Coolant run on the north wall (it used to hang mid-room under the ceiling with nothing holding it).
		SpawnPropAt(K(EMarsPropKind::PipeRun), M, FVector(160.0f, M->RoomSize.Y * 0.5f - 16.0f, M->RoomSize.Z - 82.0f), FRotator(0.0f, 180.0f, 0.0f), 0.8f, false);
		InnerHatch = Cast<AMarsRoofHatch>(SpawnHere(AMarsRoofHatch::StaticClass(), M, FVector(-180.0f, -140.0f, 0.0f), 0.0f, [&](AActor* A)
		{
			CastChecked<AMarsRoofHatch>(A)->CeilingHeight = M->RoomSize.Z;
		}));
	}

	// ---- Observation deck: armoured frames on both viewports, the horizon scanner by the front window.
	{
		AMarsBaseModule* M = MObs;
		const float HL = M->RoomSize.X * 0.5f, HW = M->RoomSize.Y * 0.5f;
		SpawnPropTinted(K(EMarsPropKind::ViewportFrame), M, FVector(0.0f, -HW, 70.0f), FRotator(0.0f, 90.0f, 0.0f), FLinearColor::White, FVector(400.0f, 1.0f, 200.0f), false);
		SpawnPropTinted(K(EMarsPropKind::ViewportFrame), M, FVector(HL, 0.0f, 70.0f), FRotator(0.0f, 180.0f, 0.0f), FLinearColor::White, FVector(400.0f, 1.0f, 200.0f), false);
		SpawnStationAt(AMarsObservationDeck::StaticClass(), M, FVector(HL - 120.0f, 70.0f, 0.0f), 0.0f);
		SpawnStation(AModuleStatusPanel::StaticClass(), M, -150.0f, +1);
	}

	// ---- Exterior: shell detail on every new module; rooftop gear only where nobody walks. The lower halves of the
	// stair tower and the chute have Floor 2 on top: "rooftop" gear there would sit inside the upper rooms (a
	// scrubber used to stand in the ladder hole and a pipe run lay across the stair well).
	UnderUpperDeck.Add(MStairLo);
	UnderUpperDeck.Add(MChuteLo);
	for (AMarsBaseModule* M : { MDome, MLounge, MCore, MObs, MStairLo, MStairHi, MChuteLo, MChuteHi })
	{
		DecorateExterior(M, false);
	}

	// ---- Roof catwalk over the lounge and the core: rails, the antenna mast, three instruments, the hatch.
	{
		const float RoofZ = MCore->RoomSize.Z + T;
		const float MidX = -(RoomL * 0.5f + T);                                  // between the lounge and the core
		const float SpanL = CQ.Size.X + 2.0f * T, HalfW = CQ.Size.Y * 0.5f + T;
		SpawnPropTinted(K(EMarsPropKind::RoofRailing), MCore, FVector(MidX, -HalfW + 4.0f, RoofZ), FRotator(0.0f, 180.0f, 0.0f), FLinearColor::White, FVector(SpanL - 8.0f, 90.0f, 1.0f), true);
		SpawnPropTinted(K(EMarsPropKind::RoofRailing), MCore, FVector(MidX, HalfW - 4.0f, RoofZ), FRotator::ZeroRotator, FLinearColor::White, FVector(SpanL - 8.0f, 90.0f, 1.0f), true);
		SpawnPropTinted(K(EMarsPropKind::RoofRailing), MCore, FVector(MidX - SpanL * 0.5f + 4.0f, 0.0f, RoofZ), FRotator(0.0f, 90.0f, 0.0f), FLinearColor::White, FVector(HalfW * 2.0f - 8.0f, 60.0f, 1.0f), true);
		SpawnPropTinted(K(EMarsPropKind::RoofRailing), MCore, FVector(MidX + SpanL * 0.5f - 4.0f, 0.0f, RoofZ), FRotator(0.0f, -90.0f, 0.0f), FLinearColor::White, FVector(HalfW * 2.0f - 8.0f, 60.0f, 1.0f), true);
		SpawnPropAt(K(EMarsPropKind::AntennaMast), MCore, FVector(MidX + 380.0f, 150.0f, RoofZ), FRotator::ZeroRotator, 1.0f, true);
		const FTransform RoofXf = FTransform(FVector(MidX, 0.0f, RoofZ)) * MCore->GetActorTransform();
		auto RoofSensor = [&](EMarsRoofSensorRole UnitRole, const FVector& LocalPos, float LocalYaw)
		{
			const FTransform Xf = FTransform(FRotator(0.0f, LocalYaw, 0.0f), LocalPos) * RoofXf;
			if (AMarsRoofSensor* Unit = World->SpawnActorDeferred<AMarsRoofSensor>(AMarsRoofSensor::StaticClass(), Xf, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
			{
				Unit->SensorRole = UnitRole;
				Unit->FinishSpawning(Xf);
				Track(Unit);
			}
		};
		RoofSensor(EMarsRoofSensorRole::WeatherMast, FVector(-330.0f, -170.0f, 0.0f), 0.0f);
		RoofSensor(EMarsRoofSensorRole::SolarTracker, FVector(-150.0f, 170.0f, 0.0f), 180.0f);
		RoofSensor(EMarsRoofSensorRole::RelayPanel, FVector(230.0f, -170.0f, 0.0f), 0.0f);
		if (InnerHatch)
		{
			const FTransform OutXf = FTransform(FVector(-180.0f, -140.0f, RoofZ)) * MCore->GetActorTransform();
			if (AMarsRoofHatch* Outer = World->SpawnActorDeferred<AMarsRoofHatch>(AMarsRoofHatch::StaticClass(), OutXf, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
			{
				Outer->bExterior = true;
				Outer->Partner = InnerHatch;
				Outer->FinishSpawning(OutXf);
				Track(Outer);
				InnerHatch->Partner = Outer;
			}
		}
	}
}

void AMarsStationGenerator::DecorateExterior(AMarsBaseModule* M, bool bRoofServices)
{
	if (!M)
	{
		return;
	}
	const float L = M->RoomSize.X, W = M->RoomSize.Y, H = M->RoomSize.Z, T = M->WallThickness;
	const float Roof = H + T;
	const bool bJunction = L <= JunctionSize + 1.0f && W <= JunctionSize + 1.0f;

	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		const bool bDoor = Side < 0 ? (M->bLeftDoorway || M->bLeftWindow) : M->bRightDoorway;
		const float DoorX = Side < 0 ? M->LeftDoorwayOffset : M->RightDoorwayOffset;
		const float OutY = Side * (W * 0.5f + T);
		// Armour buttresses.
		for (float X = -L * 0.5f + 90.0f; X <= L * 0.5f - 90.0f; X += 320.0f)
		{
			if (bDoor && FMath::Abs(X - DoorX) < 220.0f)
			{
				continue;
			}
			SpawnPropTinted(K(EMarsPropKind::Buttress), M, FVector(X, OutY, 0.0f), FRotator(0.0f, Side > 0 ? 90.0f : -90.0f, 0.0f), M->SectorColor, FVector(1.0f, 1.0f, Roof));
		}
		// Running lights along the roof edge in the sector colour.
		SpawnPropTinted(K(EMarsPropKind::SectorTrim), M, FVector(0.0f, OutY + Side * 2.0f, Roof - 18.0f), FRotator(0.0f, Side > 0 ? 0.0f : 180.0f, 0.0f), M->SectorColor, FVector(L, 4.0f, 10.0f));
	}
	// Roof: coolant pipe runs; scrubbers / greenhouse dome by sector (none under the upper deck or on it, and never
	// on a roof with an opening in it).
	if (!bRoofServices || UnderUpperDeck.Contains(M) || M->bCeilingOpening)
	{
		return;
	}
	const int32 Runs = FMath::Max(FMath::FloorToInt(L / 400.0f), 1);
	for (int32 i = 0; i < Runs; ++i)
	{
		SpawnPropAt(K(EMarsPropKind::PipeRun), M, FVector(-Runs * 200.0f + i * 400.0f, -W * 0.3f, Roof + 8.0f), FRotator::ZeroRotator, 1.4f, false);
	}
	switch (M->ModuleType)
	{
	case EMarsModuleType::AeroponicBioDome:
		SpawnPropTinted(K(EMarsPropKind::GeodesicDome), M, FVector(0.0f, 0.0f, Roof), FRotator::ZeroRotator, M->SectorColor, FVector(FMath::Min(L, W) * 0.46f, 1.0f, 1.0f), true);
		break;
	case EMarsModuleType::EvaPrep:
	case EMarsModuleType::MedicalBay:
	case EMarsModuleType::XenobiologyLab:
	case EMarsModuleType::CrewQuarters:
		SpawnPropAt(K(EMarsPropKind::ExtScrubber), M, FVector(L * 0.22f, W * 0.15f, Roof), FRotator::ZeroRotator, 1.0f, true);
		break;
	default:
		if (bJunction)
		{
			SpawnPropAt(K(EMarsPropKind::ExtScrubber), M, FVector(0.0f, 0.0f, Roof), FRotator(0.0f, 45.0f, 0.0f), 0.7f, true);
		}
		break;
	}
}
