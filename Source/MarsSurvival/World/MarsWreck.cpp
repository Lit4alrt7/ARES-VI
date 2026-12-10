#include "World/MarsWreck.h"

#include "MarsSurvival.h"
#include "AI/AriaSubsystem.h"
#include "Audio/MarsAudioManager.h"
#include "Core/MarsGameMode.h"
#include "Core/MarsHints.h"
#include "Core/MarsNarrativeDirector.h"
#include "Equipment/MarsImpactFX.h"
#include "Items/MarsInventoryComponent.h"
#include "Player/MarsCharacter.h"
#include "Player/PlayerBiometricsComponent.h"
#include "Props/MarsPropBuilder.h"
#include "Stations/MarsStoryStations.h"
#include "World/MarsAudioLog.h"
#include "World/MarsRadiationSystem.h"
#include "World/SurfaceBeacon.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/RandomStream.h"

namespace
{
	constexpr float WreckT = 20.0f;

	const FLinearColor WkInterior(0.13f, 0.135f, 0.14f);
	const FLinearColor WkFloor(0.1f, 0.1f, 0.105f);
	const FLinearColor WkPanel(0.25f, 0.255f, 0.26f);
	const FLinearColor WkPanelLight(0.4f, 0.4f, 0.39f);
	const FLinearColor WkRust(0.22f, 0.11f, 0.05f);
	const FLinearColor WkScorch(0.045f, 0.04f, 0.035f);
	const FLinearColor WkInsulation(0.6f, 0.5f, 0.2f);
	const FLinearColor WkCable(0.05f, 0.05f, 0.055f);
	const FLinearColor WkPipe(0.34f, 0.32f, 0.28f);
	const FLinearColor WkGrating(0.08f, 0.08f, 0.085f);
	const FLinearColor WkHazard(0.85f, 0.62f, 0.08f);
	const FLinearColor WkRegolith(0.55f, 0.28f, 0.14f);
	const FLinearColor WkVisor(0.03f, 0.035f, 0.05f);
	const FRotator WkAlongX(90.0f, 0.0f, 0.0f);
	const FRotator WkAlongY(0.0f, 0.0f, 90.0f);

	FLinearColor HullColor(EMarsWreckKind K)
	{
		switch (K)
		{
		case EMarsWreckKind::Meridian: return FLinearColor(0.64f, 0.6f, 0.53f);
		case EMarsWreckKind::Tethys:   return FLinearColor(0.5f, 0.46f, 0.3f);
		default:                       return FLinearColor(0.6f, 0.61f, 0.62f);
		}
	}

	FLinearColor AccentColor(EMarsWreckKind K)
	{
		switch (K)
		{
		case EMarsWreckKind::Meridian: return FLinearColor(0.75f, 0.3f, 0.06f);
		case EMarsWreckKind::Tethys:   return FLinearColor(0.8f, 0.66f, 0.1f);
		default:                       return FLinearColor(0.1f, 0.15f, 0.3f);
		}
	}

	FLinearColor SuitColorFor(EMarsWreckKind K)
	{
		switch (K)
		{
		case EMarsWreckKind::Meridian: return FLinearColor(0.72f, 0.36f, 0.1f);
		case EMarsWreckKind::Tethys:   return FLinearColor(0.8f, 0.8f, 0.76f);
		default:                       return FLinearColor(0.46f, 0.48f, 0.5f);
		}
	}

	UStaticMeshComponent* WkPart(USceneComponent* Parent, EMarsPropShape Shape, const FVector& L, const FVector& S, const FRotator& R, const FLinearColor& C,
		float E = 0.0f, bool bCol = false, FName Tag = NAME_None)
	{
		return AMarsPropBuilder::AddPart(Parent, Shape, L, S, R, C, E, bCol, Tag == NAME_None ? FName(TEXT("NoDetail")) : Tag);
	}

	/**
	 * A wall slab with rectangular holes. bAlongX: the wall runs along X at Y = Coord (thickness along Y);
	 * otherwise along Y at X = Coord. Holes: (centre along the run, width, height above Z0).
	 */
	void WkWall(USceneComponent* P, bool bAlongX, float Coord, float From, float To, float Z0, float Height, float Thick,
		TArray<FVector> Holes, const FLinearColor& C, bool bCol)
	{
		Holes.Sort([](const FVector& A, const FVector& B) { return A.X < B.X; });
		float Cursor = From;
		auto Piece = [&](float A, float B, float ZA, float ZB)
		{
			if (B - A < 1.0f || ZB - ZA < 1.0f)
			{
				return;
			}
			const float Mid = (A + B) * 0.5f, Len = B - A, ZM = (ZA + ZB) * 0.5f, ZH = ZB - ZA;
			const FVector Loc = bAlongX ? FVector(Mid, Coord, ZM) : FVector(Coord, Mid, ZM);
			const FVector Size = bAlongX ? FVector(Len, Thick, ZH) : FVector(Thick, Len, ZH);
			WkPart(P, EMarsPropShape::Box, Loc, Size, FRotator::ZeroRotator, C, 0.0f, bCol);
		};
		for (const FVector& H : Holes)
		{
			const float HA = FMath::Clamp(H.X - H.Y * 0.5f, From, To);
			const float HB = FMath::Clamp(H.X + H.Y * 0.5f, From, To);
			Piece(Cursor, HA, Z0, Z0 + Height);
			Piece(HA, HB, Z0 + FMath::Min(H.Z, Height), Z0 + Height);
			Cursor = FMath::Max(Cursor, HB);
		}
		Piece(Cursor, To, Z0, Z0 + Height);
	}

	struct FWreckLog
	{
		int32 Section;
		FVector Local;
		const TCHAR* Title;
		const TCHAR* Speaker;
		float Pitch;
		TArray<FString> Lines;
	};

	void BuildWreckLayout(EMarsWreckKind Kind, TArray<FMarsWreckSection>& Out)
	{
		Out.Reset();
		using E = FMarsWreckSection::EType;
		auto Add = [&Out](int32 Parent, int32 ParentDoor, E Type, const TCHAR* Name, float L, float W, float H, float Roll, uint8 Light, float Cramped) -> int32
		{
			FMarsWreckSection S;
			S.Type = Type;
			S.Name = Name;
			S.L = L;
			S.W = W;
			S.H = H;
			S.Roll = Roll;
			S.LightMode = Light;
			S.Cramped = Cramped;
			if (Parent != INDEX_NONE && Out.IsValidIndex(Parent) && Out[Parent].Doors.IsValidIndex(ParentDoor))
			{
				S.Frame = Out[Parent].DoorFrame(ParentDoor);
				S.EntryW = Out[Parent].Doors[ParentDoor].W;
				S.EntryH = Out[Parent].Doors[ParentDoor].H;
			}
			return Out.Add(S);
		};
		auto Door = [&Out](int32 Sec, uint8 Wall, float Offset, float W, float H, bool bOutside = false) -> int32
		{
			FMarsWreckSection::FDoor D;
			D.Wall = Wall;
			D.Offset = Offset;
			D.W = W;
			D.H = H;
			D.bOutside = bOutside;
			return Out[Sec].Doors.Add(D);
		};
		const FLinearColor Red(1.0f, 0.1f, 0.04f), Amber(1.0f, 0.42f, 0.08f), Blue(0.3f, 0.55f, 1.0f), Sick(0.55f, 0.9f, 0.35f);

		switch (Kind)
		{
		case EMarsWreckKind::Kestrel:
		{
			const int32 S0 = Add(INDEX_NONE, 0, E::Breach, TEXT("BREACH"), 520, 360, 300, 4, 4, 0.3f);
			Out[S0].EntryW = 230.0f;
			Out[S0].EntryH = 240.0f;
			Out[S0].LightColor = Amber;
			const int32 D0 = Door(S0, 1, 0, 130, 215);
			const int32 S1 = Add(S0, D0, E::Corridor, TEXT("INSTRUMENT BAY"), 900, 240, 260, -3, 2, 0.55f);
			const int32 D1a = Door(S1, 3, 470, 110, 205);
			const int32 D1b = Door(S1, 1, 0, 120, 210);
			const int32 S2 = Add(S1, D1a, E::Crew, TEXT("SLEEP STATION"), 400, 300, 250, 2, 4, 0.5f);
			const int32 S3 = Add(S1, D1b, E::Room, TEXT("SERVICE NODE"), 400, 380, 290, -2, 2, 0.4f);
			const int32 D3a = Door(S3, 3, 210, 110, 118);
			const int32 D3b = Door(S3, 1, 0, 110, 200);
			const int32 S4 = Add(S3, D3b, E::DeadEnd, TEXT("WING ROOT"), 360, 280, 260, 5, 0, 0.6f);
			const int32 S5 = Add(S3, D3a, E::Crawl, TEXT("CABLE TRUNK"), 700, 130, 130, 6, 2, 1.0f);
			const int32 D5 = Door(S5, 1, 0, 110, 118);
			const int32 S6 = Add(S5, D5, E::Core, TEXT("TRANSMITTER BAY"), 620, 440, 330, -3, 3, 0.35f);
			Out[S6].LightColor = Red;
			const int32 D6 = Door(S6, 2, 470, 110, 118);
			const int32 S7 = Add(S6, D6, E::Crawl, TEXT("MAINTENANCE TRUNK"), 640, 130, 130, -5, 4, 1.0f);
			const int32 D7 = Door(S7, 1, 0, 110, 118);
			const int32 S8 = Add(S7, D7, E::Exit, TEXT("HULL RUPTURE"), 320, 240, 240, 7, 4, 0.45f);
			Out[S8].LightColor = Amber;
			Door(S8, 1, 0, 150, 190, true);
			(void)S2; (void)S4;
			break;
		}
		case EMarsWreckKind::Meridian:
		{
			const int32 S0 = Add(INDEX_NONE, 0, E::Breach, TEXT("CARGO BREACH"), 560, 420, 340, 7, 4, 0.25f);
			Out[S0].EntryW = 280.0f;
			Out[S0].EntryH = 260.0f;
			Out[S0].LightColor = Amber;
			const int32 D0 = Door(S0, 1, 0, 160, 230);
			const int32 S1 = Add(S0, D0, E::Hold, TEXT("CARGO HOLD"), 820, 640, 420, 6, 4, 0.2f);
			Out[S1].LightColor = Amber;
			const int32 D1a = Door(S1, 1, -150, 120, 210);
			const int32 D1b = Door(S1, 2, 600, 120, 210);
			const int32 S2 = Add(S1, D1a, E::Corridor, TEXT("CREW CORRIDOR"), 600, 220, 250, 5, 2, 0.6f);
			const int32 S3 = Add(S1, D1b, E::DeadEnd, TEXT("FUEL MANIFOLD"), 380, 300, 300, 9, 0, 0.6f);
			const int32 D2a = Door(S2, 2, 300, 110, 205);
			const int32 D2b = Door(S2, 1, 0, 110, 205);
			const int32 S4 = Add(S2, D2a, E::Crew, TEXT("CREW DECK"), 600, 480, 260, 4, 4, 0.4f);
			const int32 S5 = Add(S2, D2b, E::Room, TEXT("GALLEY / MED"), 400, 360, 260, 5, 1, 0.45f);
			Out[S5].LightColor = Amber;
			const int32 D5 = Door(S5, 3, 220, 110, 118);
			const int32 S6 = Add(S5, D5, E::Crawl, TEXT("KEEL TRUNK"), 620, 130, 130, 9, 2, 1.0f);
			const int32 D6 = Door(S6, 1, 0, 120, 205);
			const int32 S7 = Add(S6, D6, E::Corridor, TEXT("ENGINE ACCESS"), 420, 260, 280, 6, 3, 0.55f);
			const int32 D7 = Door(S7, 1, 0, 130, 215);
			const int32 S8 = Add(S7, D7, E::Core, TEXT("ENGINE ROOM"), 640, 540, 380, 5, 3, 0.3f);
			Out[S8].LightColor = Red;
			const int32 D8 = Door(S8, 2, 480, 110, 118);
			const int32 S9 = Add(S8, D8, E::Crawl, TEXT("COOLANT TRUNK"), 600, 130, 130, -6, 4, 1.0f);
			const int32 D9 = Door(S9, 1, 0, 110, 118);
			const int32 S10 = Add(S9, D9, E::Exit, TEXT("ENGINE BELL RUPTURE"), 300, 260, 240, 8, 4, 0.4f);
			Out[S10].LightColor = Amber;
			Door(S10, 1, 0, 160, 190, true);
			(void)S3; (void)S4;
			break;
		}
		case EMarsWreckKind::Tethys:
		{
			const int32 S0 = Add(INDEX_NONE, 0, E::Breach, TEXT("SPLIT HULL"), 480, 340, 300, -5, 4, 0.35f);
			Out[S0].EntryW = 240.0f;
			Out[S0].EntryH = 240.0f;
			Out[S0].LightColor = Amber;
			const int32 D0 = Door(S0, 1, 0, 120, 210);
			const int32 S1 = Add(S0, D0, E::Corridor, TEXT("TANK GALLERY"), 900, 260, 280, -4, 2, 0.5f);
			const int32 D1a = Door(S1, 2, 460, 120, 210);
			const int32 D1b = Door(S1, 3, 780, 110, 118);
			const int32 S2 = Add(S1, D1a, E::DeadEnd, TEXT("ISOTOPE TANK"), 460, 400, 340, -6, 5, 0.4f);
			Out[S2].LightColor = Sick;
			const int32 S3 = Add(S1, D1b, E::Crawl, TEXT("PUMP TRUNK"), 600, 130, 130, 5, 2, 1.0f);
			const int32 D3 = Door(S3, 1, 0, 120, 205);
			const int32 S4 = Add(S3, D3, E::Core, TEXT("INFIRMARY"), 540, 420, 280, 3, 1, 0.4f);
			Out[S4].LightColor = FLinearColor(0.85f, 0.9f, 1.0f);
			const int32 D4 = Door(S4, 3, 300, 120, 205);
			const int32 S5 = Add(S4, D4, E::Exit, TEXT("THE BREAK"), 380, 300, 280, 8, 4, 0.3f);
			Out[S5].LightColor = Amber;
			Door(S5, 1, 0, 220, 240, true);
			(void)S2;
			break;
		}
		}
		(void)Blue;
	}

	/** Index of the section whose entry collapses after the objective (between the core and the way in). */
	int32 CollapseSectionFor(EMarsWreckKind Kind)
	{
		switch (Kind)
		{
		case EMarsWreckKind::Meridian: return 7;  // ENGINE ACCESS
		case EMarsWreckKind::Tethys:   return 3;  // PUMP TRUNK
		default:                       return 5;  // CABLE TRUNK
		}
	}

	int32 CoreSectionFor(EMarsWreckKind Kind)
	{
		switch (Kind)
		{
		case EMarsWreckKind::Meridian: return 8;
		case EMarsWreckKind::Tethys:   return 4;
		default:                       return 6;
		}
	}

	int32 ExitSectionFor(EMarsWreckKind Kind)
	{
		switch (Kind)
		{
		case EMarsWreckKind::Meridian: return 10;
		case EMarsWreckKind::Tethys:   return 5;
		default:                       return 8;
		}
	}
}

// ============================================================================
// Layout data
// ============================================================================

FTransform FMarsWreckSection::DoorFrame(int32 DoorIndex) const
{
	if (!Doors.IsValidIndex(DoorIndex))
	{
		return Frame;
	}
	const FDoor& D = Doors[DoorIndex];
	FVector Pos(L + WreckT, D.Offset, 0.0f);
	float Yaw = 0.0f;
	if (D.Wall == 2)
	{
		Pos = FVector(D.Offset, -(W * 0.5f + WreckT), 0.0f);
		Yaw = -90.0f;
	}
	else if (D.Wall == 3)
	{
		Pos = FVector(D.Offset, W * 0.5f + WreckT, 0.0f);
		Yaw = 90.0f;
	}
	return FTransform(FRotator(0.0f, Yaw, 0.0f), Pos) * Frame;
}

bool FMarsWreckSection::Contains(const FVector& WreckLocal, float Margin) const
{
	const FVector P = GeoFrame().InverseTransformPosition(WreckLocal);
	return P.X >= -Margin && P.X <= L + WreckT + Margin && FMath::Abs(P.Y) <= W * 0.5f + WreckT + Margin && P.Z >= -60.0f - Margin && P.Z <= H + WreckT + Margin;
}

// ============================================================================
// Wreck: statics
// ============================================================================

const TArray<FMarsWreckSite>& AMarsWreck::GetSites()
{
	static TArray<FMarsWreckSite> Sites;
	if (Sites.Num() == 0)
	{
		FMarsWreckSite K;
		K.Kind = EMarsWreckKind::Kestrel;
		K.Location = FVector2D(-88000.0f, -24000.0f);
		K.Yaw = 195.0f;
		Sites.Add(K);
		FMarsWreckSite M;
		M.Kind = EMarsWreckKind::Meridian;
		M.Location = FVector2D(34000.0f, 100000.0f);
		M.Yaw = 71.0f;
		M.PadRadius = 3800.0f;
		Sites.Add(M);
		FMarsWreckSite T;
		T.Kind = EMarsWreckKind::Tethys;
		T.Location = FVector2D(128000.0f, 62000.0f);
		T.Yaw = 26.0f;
		T.PadRadius = 3200.0f;
		Sites.Add(T);
	}
	return Sites;
}

FVector2D AMarsWreck::GetLayoutCenter(EMarsWreckKind InKind)
{
	TArray<FMarsWreckSection> Secs;
	BuildWreckLayout(InKind, Secs);
	FBox2D Bounds(ForceInit);
	for (const FMarsWreckSection& S : Secs)
	{
		const FTransform G = S.GeoFrame();
		for (int32 c = 0; c < 4; ++c)
		{
			const FVector Corner((c & 1) ? S.L + WreckT : 0.0f, (c & 2) ? S.W * 0.5f + WreckT : -S.W * 0.5f - WreckT, 0.0f);
			const FVector P = G.TransformPosition(Corner);
			Bounds += FVector2D(P.X, P.Y);
		}
	}
	return Bounds.bIsValid ? Bounds.GetCenter() : FVector2D::ZeroVector;
}

FString AMarsWreck::KindName(EMarsWreckKind InKind)
{
	switch (InKind)
	{
	case EMarsWreckKind::Meridian: return TEXT("MERIDIAN");
	case EMarsWreckKind::Tethys:   return TEXT("TETHYS");
	default:                       return TEXT("KESTREL");
	}
}

FName AMarsWreck::KindTag(EMarsWreckKind InKind) { return FName(*(TEXT("WRECK_") + KindName(InKind))); }
FName AMarsWreck::ObjectiveEvent(EMarsWreckKind InKind) { return FName(*(TEXT("Wreck_") + KindName(InKind))); }
FName AMarsWreck::EntryEvent(EMarsWreckKind InKind) { return FName(*(TEXT("Entered_") + KindName(InKind))); }
FName AMarsWreck::EscapeEvent(EMarsWreckKind InKind) { return FName(*(TEXT("Escaped_") + KindName(InKind))); }

AMarsWreck* AMarsWreck::FindWreckAt(const UObject* WorldContext, const FVector& WorldLocation, float Margin)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World)
	{
		return nullptr;
	}
	for (TActorIterator<AMarsWreck> It(World); It; ++It)
	{
		if (FVector::Dist2D(It->GetActorLocation(), WorldLocation) < 6000.0f && It->IsInside(WorldLocation, Margin))
		{
			return *It;
		}
	}
	return nullptr;
}

AMarsWreck* AMarsWreck::FindWreck(const UObject* WorldContext, EMarsWreckKind InKind)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (World)
	{
		for (TActorIterator<AMarsWreck> It(World); It; ++It)
		{
			if (It->Kind == InKind)
			{
				return *It;
			}
		}
	}
	return nullptr;
}

FString AMarsWreck::GetDisplayName() const
{
	switch (Kind)
	{
	case EMarsWreckKind::Meridian: return TEXT("MERIDIAN (ARES-III SUPPLY SHIP)");
	case EMarsWreckKind::Tethys:   return TEXT("TETHYS (ORBITAL TANKER)");
	default:                       return TEXT("KESTREL (SV-7 SURVEILLANCE PLATFORM)");
	}
}

// ============================================================================
// Wreck: queries
// ============================================================================

bool AMarsWreck::IsInside(const FVector& WorldLocation, float Margin) const
{
	const FVector Local = GetActorTransform().InverseTransformPosition(WorldLocation);
	for (const FMarsWreckSection& S : Sections)
	{
		if (S.Contains(Local, Margin))
		{
			return true;
		}
	}
	return false;
}

float AMarsWreck::GetCrampedness(const FVector& WorldLocation) const
{
	const FVector Local = GetActorTransform().InverseTransformPosition(WorldLocation);
	for (const FMarsWreckSection& S : Sections)
	{
		if (S.Contains(Local, 0.0f))
		{
			return S.Cramped;
		}
	}
	return 0.0f;
}

FString AMarsWreck::GetSectionName(const FVector& WorldLocation) const
{
	const FVector Local = GetActorTransform().InverseTransformPosition(WorldLocation);
	for (const FMarsWreckSection& S : Sections)
	{
		if (S.Contains(Local, 0.0f))
		{
			return S.Name;
		}
	}
	return FString();
}

void AMarsWreck::GetHauntPoints(TArray<FVector>& Out) const
{
	for (const FMarsWreckSection& S : Sections)
	{
		if (S.Type == FMarsWreckSection::EType::Crawl)
		{
			// The far end of a trunk: something crouched where your lamp barely reaches.
			Out.Add(WreckToWorld(S.GeoFrame().TransformPosition(FVector(S.L - 60.0f, 0.0f, 0.0f))));
			continue;
		}
		const float HW = S.W * 0.5f;
		Out.Add(WreckToWorld(S.GeoFrame().TransformPosition(FVector(S.L - 50.0f, HW - 45.0f, 0.0f))));
		Out.Add(WreckToWorld(S.GeoFrame().TransformPosition(FVector(S.L - 50.0f, -HW + 45.0f, 0.0f))));
		if (S.L > 600.0f)
		{
			Out.Add(WreckToWorld(S.GeoFrame().TransformPosition(FVector(S.L * 0.5f, HW - 40.0f, 0.0f))));
		}
	}
}

FVector AMarsWreck::GetEntryPoint() const
{
	return WreckToWorld(FVector(-260.0f, 0.0f, 20.0f));
}

FVector AMarsWreck::GetObjectivePoint() const
{
	const int32 Core = CoreSectionFor(Kind);
	if (!Sections.IsValidIndex(Core))
	{
		return GetActorLocation();
	}
	const FMarsWreckSection& S = Sections[Core];
	return WreckToWorld(S.GeoFrame().TransformPosition(FVector(S.L - 150.0f, 0.0f, 20.0f)));
}

FVector AMarsWreck::GetExitPoint() const
{
	const int32 Ex = ExitSectionFor(Kind);
	if (!Sections.IsValidIndex(Ex))
	{
		return GetEntryPoint();
	}
	const FMarsWreckSection& S = Sections[Ex];
	return WreckToWorld(S.Frame.TransformPosition(FVector(S.L + 260.0f, 0.0f, 20.0f)));
}

bool AMarsWreck::GetDevPoint(const FString& Which, FVector& OutLocation, float& OutYaw) const
{
	const float BaseYaw = GetActorRotation().Yaw;
	if (Which.Equals(TEXT("entry"), ESearchCase::IgnoreCase))
	{
		OutLocation = GetEntryPoint();
		OutYaw = BaseYaw;
		return true;
	}
	if (Which.Equals(TEXT("exit"), ESearchCase::IgnoreCase))
	{
		OutLocation = GetExitPoint();
		const int32 Ex = ExitSectionFor(Kind);
		OutYaw = Sections.IsValidIndex(Ex) ? (Sections[Ex].Frame * GetActorTransform()).Rotator().Yaw + 180.0f : BaseYaw;
		return true;
	}
	int32 Index = INDEX_NONE;
	if (Which.Equals(TEXT("core"), ESearchCase::IgnoreCase))
	{
		const int32 Core = CoreSectionFor(Kind);
		if (!Sections.IsValidIndex(Core))
		{
			return false;
		}
		OutLocation = GetObjectivePoint() + FVector(0.0f, 0.0f, 80.0f);
		OutYaw = (Sections[Core].Frame * GetActorTransform()).Rotator().Yaw;
		return true;
	}
	if (Which.IsNumeric())
	{
		Index = FCString::Atoi(*Which);
	}
	if (Sections.IsValidIndex(Index))
	{
		const FMarsWreckSection& S = Sections[Index];
		const FTransform W = S.Frame * GetActorTransform();
		OutLocation = W.TransformPosition(FVector(WreckT + 60.0f, 0.0f, 100.0f));
		OutYaw = W.Rotator().Yaw;
		return true;
	}
	return false;
}

// ============================================================================
// Wreck: construction
// ============================================================================

AMarsWreck::AMarsWreck()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.05f;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void AMarsWreck::BuildLayout(TArray<FMarsWreckSection>& Out) const
{
	BuildWreckLayout(Kind, Out);
}

void AMarsWreck::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	BuildLayout(Sections);
	AMarsPropBuilder::BuildTint = FLinearColor(1.0f, 0.62f, 0.1f);
	AMarsPropBuilder::BuildExtent = FVector(400.0f, 100.0f, 250.0f);
	FRandomStream Rng(1931 + static_cast<int32>(Kind) * 97);
	USceneComponent* Root = GetRootComponent();
	for (int32 i = 0; i < Sections.Num(); ++i)
	{
		const FTransform G = Sections[i].GeoFrame();
		USceneComponent* Pivot = AMarsPropBuilder::AddPivot(Root, G.GetLocation(), G.Rotator(), NAME_None);
		BuildSection(Pivot, Sections[i], i, Rng);
	}
	BuildExterior(Root, Rng);
}

void AMarsWreck::AddEmergencyLight(USceneComponent* Parent, const FVector& Location, const FLinearColor& Color, uint8 Mode, float Radius, bool bShadows)
{
	using S = EMarsPropShape;
	USceneComponent* H = AMarsPropBuilder::AddPivot(Parent, Location, FRotator::ZeroRotator, NAME_None);
	WkPart(H, S::Box, FVector(0, 0, 5), FVector(30, 18, 10), FRotator::ZeroRotator, WkPanel);
	WkPart(H, S::Box, FVector(0, 9.5f, -1), FVector(30, 1.5f, 8), FRotator::ZeroRotator, WkCable);
	WkPart(H, S::Box, FVector(0, -9.5f, -1), FVector(30, 1.5f, 8), FRotator::ZeroRotator, WkCable);
	for (int32 b = -1; b <= 1; ++b)
	{
		WkPart(H, S::Box, FVector(b * 10.0f, 0, -5), FVector(1.5f, 20, 1.5f), FRotator::ZeroRotator, WkCable);
	}
	WkPart(H, S::Box, FVector(0, 0, -1.5f), FVector(24, 12, 6), FRotator::ZeroRotator, Mode == 0 ? AMarsPropBuilder::ScaleRGB(Color, 0.15f) : Color,
		Mode == 0 ? 0.0f : 4.0f, false, TEXT("WreckLamp"));
	if (Mode == 0)
	{
		return; // a dead fixture: the lens is dark
	}
	UPointLightComponent* Light = NewObject<UPointLightComponent>(this, NAME_None, RF_Transactional);
	Light->CreationMethod = EComponentCreationMethod::UserConstructionScript;
	Light->SetupAttachment(H);
	Light->SetRelativeLocation(FVector(0.0f, 0.0f, -18.0f));
	Light->SetIntensityUnits(ELightUnits::Lumens);
	Light->SetIntensity(Mode == 3 ? 900.0f : Mode == 5 ? 700.0f : 480.0f);
	Light->SetAttenuationRadius(Radius);
	Light->SetLightColor(Color);
	Light->SetCastShadows(bShadows);
	Light->SetSourceRadius(6.0f);
	Light->ComponentTags.Add(TEXT("WreckLight"));
	Light->ComponentTags.Add(FName(*FString::Printf(TEXT("WLMode%d"), Mode)));
	Light->RegisterComponent();
}

void AMarsWreck::AddDebrisPile(USceneComponent* Parent, const FVector& Center, const FVector& Extent, FRandomStream& Rng, bool bCollision, FName Tag)
{
	using S = EMarsPropShape;
	const FLinearColor Hull = HullColor(Kind);
	// A few big slabs (the collision) and smaller wreckage piled on them.
	const int32 Big = 4;
	for (int32 i = 0; i < Big; ++i)
	{
		const FVector P = Center + FVector(Rng.FRandRange(-0.4f, 0.4f) * Extent.X, Rng.FRandRange(-0.5f, 0.5f) * Extent.Y, Rng.FRandRange(-0.6f, 0.2f) * Extent.Z);
		const FVector Sz(Extent.X * Rng.FRandRange(0.7f, 1.1f), Extent.Y * Rng.FRandRange(0.9f, 1.3f), Extent.Z * Rng.FRandRange(0.5f, 0.9f));
		const FRotator R(Rng.FRandRange(-25.0f, 25.0f), Rng.FRandRange(-30.0f, 30.0f), Rng.FRandRange(-25.0f, 25.0f));
		const FLinearColor C = i == 0 ? WkInsulation : (i % 2 ? AMarsPropBuilder::ScaleRGB(Hull, 0.55f) : WkPanel);
		WkPart(Parent, S::Box, P, Sz, R, C, 0.0f, bCollision, Tag);
	}
	for (int32 i = 0; i < 10; ++i)
	{
		const FVector P = Center + FVector(Rng.FRandRange(-0.6f, 0.6f) * Extent.X, Rng.FRandRange(-0.6f, 0.6f) * Extent.Y, Rng.FRandRange(-0.3f, 0.6f) * Extent.Z);
		const bool bBeam = Rng.FRand() < 0.45f;
		const FVector Sz = bBeam ? FVector(Rng.FRandRange(120.0f, 260.0f), 12.0f, 18.0f) : FVector(Rng.FRandRange(30.0f, 90.0f), Rng.FRandRange(4.0f, 40.0f), Rng.FRandRange(20.0f, 70.0f));
		const FRotator R(Rng.FRandRange(-50.0f, 50.0f), Rng.FRandRange(0.0f, 180.0f), Rng.FRandRange(-50.0f, 50.0f));
		WkPart(Parent, S::Box, P, Sz, R, bBeam ? WkPipe : (Rng.FRand() < 0.3f ? WkRust : AMarsPropBuilder::ScaleRGB(Hull, 0.7f)), 0.0f, false, Tag);
	}
}

void AMarsWreck::AddRemains(USceneComponent* Parent, const FVector& Location, float Yaw, int32 Pose, const FLinearColor& SuitColor)
{
	using S = EMarsPropShape;
	USceneComponent* R = AMarsPropBuilder::AddPivot(Parent, Location, FRotator(0.0f, Yaw, 0.0f), NAME_None);
	const FLinearColor Suit = AMarsPropBuilder::ScaleRGB(SuitColor, 0.75f);
	const FLinearColor SuitDark = AMarsPropBuilder::ScaleRGB(SuitColor, 0.45f);
	const FLinearColor Pack(0.16f, 0.16f, 0.17f);
	if (Pose == 0)
	{
		// Sitting against a bulkhead (behind = -X), legs out along +X, head fallen to one side.
		WkPart(R, S::Box, FVector(0, 0, 13), FVector(28, 34, 18), FRotator::ZeroRotator, SuitDark);
		WkPart(R, S::Box, FVector(-6, 0, 42), FVector(22, 36, 46), FRotator(16, 0, 0), Suit);
		WkPart(R, S::Box, FVector(-22, 0, 44), FVector(12, 30, 40), FRotator(16, 0, 0), Pack);
		WkPart(R, S::Box, FVector(-4, 0, 50), FVector(23, 30, 4), FRotator(16, 0, 0), SuitDark);   // chest harness
		WkPart(R, S::Sphere, FVector(-8, 10, 72), FVector(29, 29, 31), FRotator(0, 0, 18), FLinearColor(0.78f, 0.78f, 0.76f));
		WkPart(R, S::Sphere, FVector(2, 12, 70), FVector(14, 22, 18), FRotator(0, 0, 18), WkVisor);
		for (int32 s = -1; s <= 1; s += 2)
		{
			WkPart(R, S::Cylinder, FVector(22, s * 10.0f, 10), FVector(14, 14, 40), WkAlongX, Suit);
			WkPart(R, S::Cylinder, FVector(58, s * 13.0f, 8), FVector(12, 12, 36), FRotator(90, s * 6.0f, 0), Suit);
			WkPart(R, S::Box, FVector(80, s * 15.0f, 10), FVector(16, 11, 16), FRotator(0, s * 6.0f, 0), Pack);
			WkPart(R, S::Cylinder, FVector(-2, s * 22.0f, 34), FVector(10, 10, 36), FRotator(-35, 0, s * 12.0f), Suit);   // arm
			WkPart(R, S::Sphere, FVector(10, s * 25.0f, 16), FVector(11, 9, 9), FRotator::ZeroRotator, Pack);               // glove
		}
		return;
	}
	if (Pose == 1)
	{
		// Face down along +X, one arm reaching ahead.
		WkPart(R, S::Box, FVector(0, 0, 12), FVector(52, 36, 20), FRotator::ZeroRotator, Suit);
		WkPart(R, S::Box, FVector(0, 0, 27), FVector(40, 30, 12), FRotator::ZeroRotator, Pack);
		WkPart(R, S::Sphere, FVector(38, 4, 15), FVector(28, 28, 28), FRotator::ZeroRotator, FLinearColor(0.78f, 0.78f, 0.76f));
		WkPart(R, S::Cylinder, FVector(-46, 9, 8), FVector(13, 13, 56), WkAlongX, Suit);
		WkPart(R, S::Cylinder, FVector(-48, -11, 8), FVector(13, 13, 56), FRotator(90, -8, 0), Suit);
		WkPart(R, S::Box, FVector(-80, 9, 9), FVector(10, 11, 16), FRotator::ZeroRotator, Pack);
		WkPart(R, S::Box, FVector(-81, -15, 9), FVector(10, 11, 16), FRotator::ZeroRotator, Pack);
		WkPart(R, S::Cylinder, FVector(52, 26, 7), FVector(10, 10, 54), WkAlongX, Suit);   // reaching arm
		WkPart(R, S::Sphere, FVector(82, 26, 7), FVector(11, 9, 8), FRotator::ZeroRotator, Pack);
		WkPart(R, S::Cylinder, FVector(10, -26, 8), FVector(10, 10, 40), FRotator(90, 20, 0), Suit);
		return;
	}
	// Pose 2: zipped into a sleeping bag strapped to the wall, helmet off beside it.
	WkPart(R, S::Box, FVector(0, 0, 18), FVector(180, 52, 30), FRotator::ZeroRotator, FLinearColor(0.12f, 0.2f, 0.28f));
	WkPart(R, S::Sphere, FVector(84, 0, 26), FVector(40, 50, 30), FRotator::ZeroRotator, FLinearColor(0.12f, 0.2f, 0.28f));
	for (int32 st = -1; st <= 1; ++st)
	{
		WkPart(R, S::Box, FVector(st * 55.0f, 0, 34), FVector(6, 56, 2), FRotator::ZeroRotator, WkHazard);
	}
	WkPart(R, S::Sphere, FVector(40, 50, 15), FVector(28, 28, 30), FRotator(0, 0, 80), FLinearColor(0.78f, 0.78f, 0.76f));
	WkPart(R, S::Box, FVector(-30, 46, 2), FVector(14, 10, 1), FRotator(0, 20, 0), FLinearColor(0.9f, 0.85f, 0.7f), 0.4f);   // a photo
}

void AMarsWreck::BuildSection(USceneComponent* Pivot, const FMarsWreckSection& S, int32 Index, FRandomStream& Rng)
{
	using Sh = EMarsPropShape;
	using E = FMarsWreckSection::EType;
	const float T = WreckT, L = S.L, W = S.W, H = S.H, HW = W * 0.5f;
	const FLinearColor Hull = HullColor(Kind);
	const FLinearColor Accent = AccentColor(Kind);
	const bool bCrawl = S.Type == E::Crawl;

	// ---- Structure (collision) ----
	WkPart(Pivot, Sh::Box, FVector((L + T) * 0.5f, 0, -T * 0.5f), FVector(L + T, W + 2 * T, T), FRotator::ZeroRotator, WkFloor, 0.0f, true);
	WkPart(Pivot, Sh::Box, FVector((L + T) * 0.5f, 0, H + T * 0.5f), FVector(L + T, W + 2 * T, T), FRotator::ZeroRotator, WkInterior, 0.0f, true);
	WkPart(Pivot, Sh::Box, FVector((L + T) * 0.5f, 0, -T - 130.0f), FVector(L + T, W + 2 * T, 260.0f), FRotator::ZeroRotator, AMarsPropBuilder::ScaleRGB(Hull, 0.35f), 0.0f, true);

	TArray<FVector> Back = { FVector(0.0f, S.EntryW, S.EntryH) };
	TArray<FVector> Front, Left, Right;
	bool bFrontChild = false;
	for (const FMarsWreckSection::FDoor& D : S.Doors)
	{
		const FVector Hole(D.Offset, D.W, D.H);
		if (D.Wall == 2) { Left.Add(Hole); }
		else if (D.Wall == 3) { Right.Add(Hole); }
		else { Front.Add(Hole); bFrontChild |= !D.bOutside; }
	}
	WkWall(Pivot, false, T * 0.5f, -HW - T, HW + T, 0.0f, H, T, Back, WkInterior, true);
	WkWall(Pivot, false, L + T * 0.5f, -HW - T, HW + T, 0.0f, H, T, Front, WkInterior, true);
	WkWall(Pivot, true, -HW - T * 0.5f, T, L, 0.0f, H, T, Left, WkInterior, true);
	WkWall(Pivot, true, HW + T * 0.5f, T, L, 0.0f, H, T, Right, WkInterior, true);

	// ---- Hull skin (outside, no collision) + bolts ----
	USceneComponent* Skin = AMarsPropBuilder::AddPivot(Pivot, FVector::ZeroVector, FRotator::ZeroRotator, NAME_None);
	auto Lift = [](TArray<FVector> In, float Dz) { for (FVector& V : In) { V.Z += Dz; } return In; };
	const float SkinZ0 = -50.0f, SkinH = H + T + 50.0f;
	WkWall(Skin, true, -HW - T - 3.0f, 0.0f, L + T, SkinZ0, SkinH, 6.0f, Lift(Left, 50.0f), Hull, false);
	WkWall(Skin, true, HW + T + 3.0f, 0.0f, L + T, SkinZ0, SkinH, 6.0f, Lift(Right, 50.0f), Hull, false);
	WkPart(Skin, Sh::Box, FVector((L + T) * 0.5f, 0, H + T + 3.0f), FVector(L + T, W + 2 * T + 12.0f, 6.0f), FRotator::ZeroRotator, Hull);
	if (Index == 0)
	{
		WkWall(Skin, false, -3.0f, -HW - T - 6.0f, HW + T + 6.0f, SkinZ0, SkinH, 6.0f, Lift(Back, 50.0f), Hull, false);
	}
	if (!bFrontChild)
	{
		WkWall(Skin, false, L + T + 3.0f, -HW - T - 6.0f, HW + T + 6.0f, SkinZ0, SkinH, 6.0f, Lift(Front, 50.0f), Hull, false);
	}
	// Chamfered top edges and rib bands (skip a band where a side door cuts the skin).
	for (int32 s = -1; s <= 1; s += 2)
	{
		WkPart(Skin, Sh::Box, FVector((L + T) * 0.5f, s * (HW + T - 4.0f), H + T + 2.0f), FVector(L + T, 34.0f, 7.0f), FRotator(0, 0, s * 45.0f), AMarsPropBuilder::ScaleRGB(Hull, 0.88f));
	}
	for (float X = 70.0f; X < L; X += 170.0f)
	{
		WkPart(Skin, Sh::Box, FVector(X, 0, H + T + 8.0f), FVector(16, W + 2 * T + 16.0f, 5), FRotator::ZeroRotator, AMarsPropBuilder::ScaleRGB(Hull, 0.75f));
		for (int32 s = -1; s <= 1; s += 2)
		{
			bool bDoor = false;
			for (const FVector& Hole : (s < 0 ? Left : Right))
			{
				bDoor |= FMath::Abs(Hole.X - X) < Hole.Y * 0.5f + 20.0f;
			}
			if (!bDoor)
			{
				WkPart(Skin, Sh::Box, FVector(X, s * (HW + T + 8.0f), (H + T) * 0.5f - 25.0f), FVector(16, 5, H + T + 50.0f), FRotator::ZeroRotator, AMarsPropBuilder::ScaleRGB(Hull, 0.75f));
			}
		}
	}
	// Re-entry scorch and an accent stripe along the flank.
	for (int32 s = -1; s <= 1; s += 2)
	{
		WkPart(Skin, Sh::Box, FVector((L + T) * 0.5f, s * (HW + T + 6.5f), H * 0.62f), FVector(L + T - 30.0f, 1.0f, 22.0f), FRotator::ZeroRotator, Accent);
		for (int32 b = 0; b < 3; ++b)
		{
			const float X = Rng.FRandRange(40.0f, L - 40.0f);
			bool bDoor = false;
			for (const FVector& Hole : (s < 0 ? Left : Right))
			{
				bDoor |= FMath::Abs(Hole.X - X) < Hole.Y * 0.5f + 80.0f;
			}
			if (!bDoor)
			{
				WkPart(Skin, Sh::Box, FVector(X, s * (HW + T + 7.0f), Rng.FRandRange(H * 0.2f, H * 0.9f)), FVector(Rng.FRandRange(60.0f, 160.0f), 1.0f, Rng.FRandRange(40.0f, 110.0f)),
					FRotator(0, 0, Rng.FRandRange(-20.0f, 20.0f)), WkScorch);
			}
		}
	}
	AMarsPropBuilder::AddHardSurfaceDetail(Skin);

	// ---- Interior: frames (ribs), lining panels, grating, conduits ----
	const float RibStep = bCrawl ? 70.0f : 120.0f;
	for (float X = T + 40.0f; X < L - 20.0f; X += RibStep)
	{
		for (int32 s = -1; s <= 1; s += 2)
		{
			bool bDoor = false;
			for (const FVector& Hole : (s < 0 ? Left : Right))
			{
				bDoor |= FMath::Abs(Hole.X - X) < Hole.Y * 0.5f + 10.0f;
			}
			if (!bDoor)
			{
				WkPart(Pivot, Sh::Box, FVector(X, s * (HW - 5.0f), H * 0.5f), FVector(10, 10, H), FRotator::ZeroRotator, WkPanel);
			}
		}
		WkPart(Pivot, Sh::Box, FVector(X, 0, H - 6.0f), FVector(10, W, 12), FRotator::ZeroRotator, WkPanel);
		if (bCrawl)
		{
			WkPart(Pivot, Sh::Box, FVector(X, 0, 2.0f), FVector(10, W, 4), FRotator::ZeroRotator, WkGrating);
		}
	}
	if (!bCrawl)
	{
		for (float X = T + 10.0f; X < L - 70.0f; X += 110.0f)
		{
			for (int32 s = -1; s <= 1; s += 2)
			{
				bool bDoor = false;
				for (const FVector& Hole : (s < 0 ? Left : Right))
				{
					bDoor |= FMath::Abs(Hole.X - (X + 55.0f)) < Hole.Y * 0.5f + 60.0f;
				}
				const float Roll = Rng.FRand();
				if (bDoor || Roll < 0.14f)
				{
					continue; // missing panel: the dark cavity behind
				}
				if (Roll < 0.26f)
				{
					// Hanging off its top bracket.
					WkPart(Pivot, Sh::Box, FVector(X + 55.0f, s * (HW - 16.0f), H * 0.55f), FVector(96, 3, H * 0.5f), FRotator(Rng.FRandRange(-12.0f, 12.0f), 0, s * Rng.FRandRange(16.0f, 32.0f)), WkPanelLight);
					continue;
				}
				WkPart(Pivot, Sh::Box, FVector(X + 55.0f, s * (HW - 2.0f), H * 0.48f), FVector(100, 3, H * 0.56f), FRotator::ZeroRotator, Rng.FRand() < 0.2f ? WkRust : WkPanelLight);
			}
		}
		// Diamond-plate runner with a missing grate.
		const float RunW = FMath::Min(W - 50.0f, 130.0f);
		WkPart(Pivot, Sh::Box, FVector(T + (L - T) * 0.3f, 0, 1.0f), FVector((L - T) * 0.55f, RunW, 2.0f), FRotator::ZeroRotator, WkGrating);
		WkPart(Pivot, Sh::Box, FVector(T + (L - T) * 0.82f, 0, 1.0f), FVector((L - T) * 0.3f, RunW, 2.0f), FRotator::ZeroRotator, WkGrating);
	}
	// Conduits along a ceiling corner; one run broken with its ends sagging.
	{
		const float Y1 = -HW + (bCrawl ? 14.0f : 24.0f);
		const float Z1 = H - (bCrawl ? 16.0f : 26.0f);
		const float Break = Rng.FRandRange(0.35f, 0.65f) * L;
		WkPart(Pivot, Sh::Cylinder, FVector((T + Break - 30.0f) * 0.5f, Y1, Z1), FVector(10, 10, Break - 30.0f - T), WkAlongX, WkPipe);
		WkPart(Pivot, Sh::Cylinder, FVector((Break + 30.0f + L) * 0.5f, Y1, Z1), FVector(10, 10, L - Break - 30.0f), WkAlongX, WkPipe);
		WkPart(Pivot, Sh::Cylinder, FVector(Break - 34.0f, Y1, Z1 - 16.0f), FVector(10, 10, 34), FRotator(20, 0, 0), WkPipe);
		WkPart(Pivot, Sh::Cylinder, FVector(Break + 32.0f, Y1, Z1 - 22.0f), FVector(10, 10, 46), FRotator(-28, 0, 0), WkPipe);
		WkPart(Pivot, Sh::Cylinder, FVector(L * 0.5f, HW - 18.0f, H - 20.0f), FVector(6, 6, L - T - 10.0f), WkAlongX, WkCable);
		WkPart(Pivot, Sh::Cylinder, FVector(L * 0.5f, HW - 30.0f, H - 14.0f), FVector(4, 4, L - T - 10.0f), WkAlongX, Accent);
	}
	// Hanging cable (loops and loose ends).
	const int32 NumCables = bCrawl ? 3 : 5;
	for (int32 c = 0; c < NumCables; ++c)
	{
		const float X = Rng.FRandRange(T + 40.0f, L - 40.0f);
		const float Y = Rng.FRandRange(-HW + 20.0f, HW - 20.0f);
		const float Len = bCrawl ? Rng.FRandRange(25.0f, 50.0f) : Rng.FRandRange(50.0f, 130.0f);
		const float Tilt = Rng.FRandRange(-14.0f, 14.0f);
		WkPart(Pivot, Sh::Cylinder, FVector(X, Y, H - Len * 0.5f), FVector(3, 3, Len), FRotator(Tilt, 0, Rng.FRandRange(-10.0f, 10.0f)), WkCable);
		if (Rng.FRand() < 0.4f)
		{
			WkPart(Pivot, Sh::Cylinder, FVector(X + 18.0f, Y, H - Len * 0.42f), FVector(3, 3, Len * 0.85f), FRotator(-Tilt - 10.0f, 0, 0), WkCable);
		}
	}
	// Twisted metal: plates bent in from the ceiling and the walls (never across the walking line).
	const int32 NumTwisted = S.Type == E::Breach ? 6 : (bCrawl ? 2 : 3);
	for (int32 p = 0; p < NumTwisted; ++p)
	{
		const bool bCeiling = Rng.FRand() < 0.5f || bCrawl;
		const float X = Rng.FRandRange(T + 60.0f, L - 40.0f);
		const float Side = Rng.FRand() < 0.5f ? -1.0f : 1.0f;
		const FVector Pos = bCeiling ? FVector(X, Side * Rng.FRandRange(HW * 0.3f, HW * 0.7f), H - (bCrawl ? 12.0f : 28.0f))
			: FVector(X, Side * (HW - 22.0f), Rng.FRandRange(H * 0.45f, H * 0.85f));
		const FVector Size(Rng.FRandRange(50.0f, bCrawl ? 70.0f : 160.0f), 3.0f, Rng.FRandRange(26.0f, bCrawl ? 30.0f : 70.0f));
		const FRotator R = bCeiling ? FRotator(Rng.FRandRange(-20.0f, 20.0f), Rng.FRandRange(-40.0f, 40.0f), 90.0f + Rng.FRandRange(-35.0f, 35.0f))
			: FRotator(Rng.FRandRange(-35.0f, 35.0f), Rng.FRandRange(-15.0f, 15.0f), Side * Rng.FRandRange(10.0f, 40.0f));
		WkPart(Pivot, Sh::Box, Pos, Size, R, Rng.FRand() < 0.35f ? WkRust : AMarsPropBuilder::ScaleRGB(Hull, 0.6f));
	}
	// Floor debris along the walls.
	for (int32 d = 0; d < (bCrawl ? 3 : 6); ++d)
	{
		const float X = Rng.FRandRange(T + 30.0f, L - 30.0f);
		const float Y = (Rng.FRand() < 0.5f ? -1.0f : 1.0f) * Rng.FRandRange(HW * 0.55f, HW - 18.0f);
		const float Sz = Rng.FRandRange(6.0f, bCrawl ? 14.0f : 30.0f);
		if (Rng.FRand() < 0.35f)
		{
			WkPart(Pivot, Sh::Cylinder, FVector(X, Y, 4), FVector(Sz * 0.4f, Sz * 0.4f, Sz * 2.0f), FRotator(90, Rng.FRandRange(0.0f, 180.0f), 0), WkPipe);
		}
		else
		{
			WkPart(Pivot, Sh::Box, FVector(X, Y, Sz * 0.3f), FVector(Sz, Sz * 0.8f, Sz * 0.6f), FRotator(Rng.FRandRange(-20.0f, 20.0f), Rng.FRandRange(0.0f, 180.0f), Rng.FRandRange(-20.0f, 20.0f)),
				Rng.FRand() < 0.5f ? WkPanel : WkInsulation);
		}
	}
	// Scorch on the ceiling and a wall.
	WkPart(Pivot, Sh::Box, FVector(Rng.FRandRange(L * 0.3f, L * 0.7f), Rng.FRandRange(-HW * 0.4f, HW * 0.4f), H - 1.0f), FVector(Rng.FRandRange(80.0f, 200.0f), Rng.FRandRange(50.0f, 120.0f), 1.0f), FRotator(0, Rng.FRandRange(0.0f, 90.0f), 0), WkScorch);

	// ---- Light ----
	const bool bShadows = S.Type == E::Core;
	AddEmergencyLight(Pivot, FVector(L * 0.5f, bCrawl ? 0.0f : HW * 0.35f, H - 12.0f), S.LightColor, S.LightMode, FMath::Clamp(FMath::Max(L, W) * 0.95f, 420.0f, 1100.0f), bShadows);

	// ---- Type-specific dressing ----
	const FLinearColor SuitC = SuitColorFor(Kind);
	switch (S.Type)
	{
	case E::Breach:
	{
		// Torn hull petals around the hole, bent outward.
		for (int32 p = 0; p < 8; ++p)
		{
			const float A = p / 8.0f * 2.0f * PI;
			const FVector Edge(T * 0.5f, FMath::Cos(A) * S.EntryW * 0.55f, S.EntryH * 0.5f + FMath::Sin(A) * S.EntryH * 0.55f);
			if (Edge.Z < 20.0f)
			{
				continue;
			}
			WkPart(Pivot, Sh::Box, Edge + FVector(-22.0f, 0, 0), FVector(Rng.FRandRange(50.0f, 90.0f), 4.0f, Rng.FRandRange(30.0f, 60.0f)),
				FRotator(Rng.FRandRange(-25.0f, 25.0f), 90.0f + FMath::RadiansToDegrees(A) * 0.2f, FMath::RadiansToDegrees(A)), AMarsPropBuilder::ScaleRGB(Hull, 0.8f));
		}
		// Regolith blown in through the hole, and a rubble step outside.
		WkPart(Pivot, Sh::Sphere, FVector(T + 70.0f, 20.0f, -6.0f), FVector(220.0f, S.EntryW * 0.9f, 24.0f), FRotator::ZeroRotator, WkRegolith);
		WkPart(Pivot, Sh::Box, FVector(-70.0f, 0, -14.0f), FVector(150.0f, S.EntryW * 0.8f, 30.0f), FRotator(-9.0f, 0, 0), AMarsPropBuilder::ScaleRGB(Hull, 0.45f), 0.0f, true);
		AddRemains(Pivot, FVector(L - 120.0f, -HW + 40.0f, 0.0f), 90.0f, 1, SuitC);
		break;
	}
	case E::Hold:
	{
		// Racks along both sides, loose crates, a container fallen against the wall, tie-down straps.
		for (int32 r = 0; r < 3; ++r)
		{
			for (int32 s = -1; s <= 1; s += 2)
			{
				USceneComponent* RackPivot = AMarsPropBuilder::AddPivot(Pivot, FVector(T + 120.0f + r * 220.0f, s * (HW - 50.0f), 0.0f), FRotator(0, s < 0 ? 90.0f : -90.0f, 0), NAME_None);
				AMarsPropBuilder::BuildProp(RackPivot, EMarsPropKind::CargoRack, 1.0f, true);
			}
		}
		WkPart(Pivot, Sh::Box, FVector(L - 160.0f, HW - 120.0f, 110.0f), FVector(240.0f, 150.0f, 230.0f), FRotator(0, 8.0f, 14.0f), Accent, 0.0f, true);
		for (int32 c = 0; c < 4; ++c)
		{
			USceneComponent* CratePivot = AMarsPropBuilder::AddPivot(Pivot, FVector(T + 200.0f + c * 140.0f, (c % 2 ? -1.0f : 1.0f) * (HW - 170.0f), 0.0f), FRotator(0, Rng.FRandRange(-30.0f, 30.0f), 0), NAME_None);
			AMarsPropBuilder::BuildProp(CratePivot, EMarsPropKind::Crate, 1.0f, true);
		}
		for (int32 st = 0; st < 4; ++st)
		{
			WkPart(Pivot, Sh::Box, FVector(T + 150.0f + st * 160.0f, 0, H * 0.5f), FVector(4.0f, 3.0f, H * 0.9f), FRotator(0, 0, Rng.FRandRange(-30.0f, 30.0f)), WkHazard);
		}
		break;
	}
	case E::Crew:
	{
		for (int32 b = 0; b < 2; ++b)
		{
			USceneComponent* BunkPivot = AMarsPropBuilder::AddPivot(Pivot, FVector(T + 110.0f + b * 190.0f, HW - 55.0f, 0.0f), FRotator(0, -90.0f, 0), NAME_None);
			AMarsPropBuilder::BuildProp(BunkPivot, EMarsPropKind::Bunk, 1.0f, true);
		}
		AddRemains(Pivot, FVector(L - 70.0f, -HW + 40.0f, 0.0f), 180.0f, 0, SuitC);
		AddRemains(Pivot, FVector(T + 130.0f, -HW + 34.0f, 0.0f), 0.0f, 2, SuitC);
		WkPart(Pivot, Sh::Box, FVector(L * 0.5f, -HW * 0.2f, 38.0f), FVector(70, 50, 4), FRotator(0, 12, 6), WkPanel);   // table, knocked askew
		WkPart(Pivot, Sh::Box, FVector(L * 0.5f, -HW * 0.2f, 18.0f), FVector(8, 8, 36), FRotator::ZeroRotator, WkPipe);
		WkPart(Pivot, Sh::Box, FVector(L * 0.5f + 10.0f, -HW * 0.2f, 41.0f), FVector(20, 14, 1.5f), FRotator(0, 30, 6), FLinearColor(0.2f, 0.5f, 0.6f), 0.8f);   // dim tablet
		break;
	}
	case E::Room:
	{
		for (int32 l = 0; l < 3; ++l)
		{
			USceneComponent* LockerPivot = AMarsPropBuilder::AddPivot(Pivot, FVector(T + 80.0f + l * 90.0f, -HW + 30.0f, 0.0f), FRotator(0, 90.0f, 0), NAME_None);
			AMarsPropBuilder::BuildProp(LockerPivot, EMarsPropKind::WallLocker, 1.0f, true);
		}
		WkPart(Pivot, Sh::Box, FVector(L * 0.6f, HW * 0.35f, 40.0f), FVector(90, 60, 5), FRotator(4, -8, 0), WkPanel, 0.0f, true);
		AddRemains(Pivot, FVector(L - 60.0f, HW - 60.0f, 0.0f), 200.0f, 0, SuitC);
		break;
	}
	case E::Crawl:
	{
		// Conduits low along both sides, a drip of coolant, hazard chevrons at the mouth.
		for (int32 s = -1; s <= 1; s += 2)
		{
			WkPart(Pivot, Sh::Cylinder, FVector(L * 0.5f, s * (HW - 14.0f), 30.0f), FVector(8, 8, L - T - 20.0f), WkAlongX, s < 0 ? WkPipe : Accent);
		}
		WkPart(Pivot, Sh::Box, FVector(T + 6.0f, 0, H - 8.0f), FVector(2, W - 10.0f, 10), FRotator::ZeroRotator, WkHazard);
		WkPart(Pivot, Sh::Box, FVector(L - 6.0f, 0, H - 8.0f), FVector(2, W - 10.0f, 10), FRotator::ZeroRotator, WkHazard);
		break;
	}
	case E::DeadEnd:
	{
		// The far end has come down: a wall of debris (solid). Somebody did not get out.
		AddDebrisPile(Pivot, FVector(L - 90.0f, 0.0f, H * 0.42f), FVector(160.0f, W * 0.85f, H * 0.75f), Rng, true, NAME_None);
		AddRemains(Pivot, FVector(L * 0.45f, -HW + 40.0f, 0.0f), 30.0f, 0, SuitC);
		break;
	}
	case E::Core:
	{
		// The hot machine on one side, racks on the other, and the objective console on the front wall.
		const FVector Src(L * 0.45f, -HW + 85.0f, 0.0f);
		if (Kind == EMarsWreckKind::Kestrel)
		{
			// Cracked RTG: finned cylinder with a blue Cherenkov seam.
			WkPart(Pivot, Sh::Cylinder, Src + FVector(0, 0, 70), FVector(70, 70, 140), FRotator::ZeroRotator, FLinearColor(0.3f, 0.3f, 0.32f), 0.0f, true);
			for (int32 f = 0; f < 8; ++f)
			{
				const float A = f * 45.0f;
				WkPart(Pivot, Sh::Box, Src + FVector(FMath::Cos(FMath::DegreesToRadians(A)) * 42.0f, FMath::Sin(FMath::DegreesToRadians(A)) * 42.0f, 70), FVector(18, 3, 120), FRotator(0, A, 0), WkPanel);
			}
			WkPart(Pivot, Sh::Box, Src + FVector(36, 0, 80), FVector(2, 8, 90), FRotator(0, 0, 8), FLinearColor(0.3f, 0.6f, 1.0f), 12.0f);
			for (int32 r = 0; r < 2; ++r)
			{
				USceneComponent* RackPivot = AMarsPropBuilder::AddPivot(Pivot, FVector(T + 120.0f + r * 120.0f, HW - 40.0f, 0.0f), FRotator(0, -90.0f, 0), NAME_None);
				AMarsPropBuilder::BuildProp(RackPivot, EMarsPropKind::ServerRack, 1.0f, true);
			}
		}
		else if (Kind == EMarsWreckKind::Meridian)
		{
			// Reactor pressure vessel, split along a seam; broken coolant loops.
			WkPart(Pivot, Sh::Cylinder, Src + FVector(0, 30, 130), FVector(150, 150, 260), FRotator::ZeroRotator, FLinearColor(0.34f, 0.33f, 0.3f), 0.0f, true);
			WkPart(Pivot, Sh::Sphere, Src + FVector(0, 30, 262), FVector(150, 150, 70), FRotator::ZeroRotator, FLinearColor(0.34f, 0.33f, 0.3f));
			WkPart(Pivot, Sh::Box, Src + FVector(76, 30, 140), FVector(2, 10, 200), FRotator(0, 0, -6), FLinearColor(0.3f, 0.6f, 1.0f), 14.0f);
			for (int32 b = 0; b < 4; ++b)
			{
				WkPart(Pivot, Sh::Cylinder, Src + FVector(0, 30, 40.0f + b * 60.0f), FVector(158, 158, 8), FRotator::ZeroRotator, WkPanel);
			}
			WkPart(Pivot, Sh::Cylinder, Src + FVector(120, 0, 220), FVector(20, 20, 200), FRotator(0, 0, 90), WkPipe);
			WkPart(Pivot, Sh::Cylinder, Src + FVector(160, -10, 160), FVector(20, 20, 100), FRotator(50, 0, 0), WkPipe);
			WkPart(Pivot, Sh::Box, FVector(T + 60.0f, HW - 40.0f, 60.0f), FVector(60, 50, 120), FRotator::ZeroRotator, WkPanel, 0.0f, true);
			WkPart(Pivot, Sh::Box, FVector(T + 90.5f, HW - 40.0f, 90.0f), FVector(1, 40, 40), FRotator::ZeroRotator, FLinearColor(0.8f, 0.15f, 0.05f), 2.5f);
		}
		else
		{
			// Infirmary: scanner bed, med cabinets, the doctor at the desk.
			USceneComponent* BedPivot = AMarsPropBuilder::AddPivot(Pivot, FVector(L * 0.45f, -HW + 80.0f, 0.0f), FRotator(0, 0, 0), NAME_None);
			AMarsPropBuilder::BuildProp(BedPivot, EMarsPropKind::ScannerBed, 1.0f, true);
			for (int32 m = 0; m < 2; ++m)
			{
				USceneComponent* CabPivot = AMarsPropBuilder::AddPivot(Pivot, FVector(T + 90.0f + m * 100.0f, HW - 25.0f, 0.0f), FRotator(0, -90.0f, 0), NAME_None);
				AMarsPropBuilder::BuildProp(CabPivot, EMarsPropKind::MedCabinet, 1.0f, true);
			}
			AddRemains(Pivot, FVector(T + 70.0f, -HW + 40.0f, 0.0f), 0.0f, 0, SuitC);
		}
		// Radiation trefoil plate on the wall by the source (no text).
		WkPart(Pivot, Sh::Cylinder, FVector(L * 0.45f, -HW + 2.5f, H * 0.62f), FVector(44, 44, 1.5f), FRotator(0, 0, 90), WkHazard, 0.6f);
		for (int32 b = 0; b < 3; ++b)
		{
			WkPart(Pivot, Sh::Box, FVector(L * 0.45f + FMath::Cos(FMath::DegreesToRadians(90.0f + b * 120.0f)) * 11.0f, -HW + 1.5f, H * 0.62f + FMath::Sin(FMath::DegreesToRadians(90.0f + b * 120.0f)) * 11.0f),
				FVector(12, 1.0f, 14), FRotator(b * 120.0f, 0, 0), WkCable);
		}
		// Blue core glow (steady pulse) beside the source.
		AddEmergencyLight(Pivot, FVector(L * 0.45f, -HW + 120.0f, H - 14.0f), FLinearColor(0.3f, 0.55f, 1.0f), 5, 520.0f, false);
		break;
	}
	case E::Exit:
	{
		// Light from the rupture; the deck tears away into a rubble slope outside.
		WkPart(Pivot, Sh::Box, FVector(L + T + 90.0f, 0, -16.0f), FVector(190.0f, 160.0f, 34.0f), FRotator(10.0f, 0, 0), AMarsPropBuilder::ScaleRGB(Hull, 0.45f), 0.0f, true);
		for (int32 p = 0; p < 5; ++p)
		{
			const float A = p / 5.0f * PI;
			WkPart(Pivot, Sh::Box, FVector(L + T + 20.0f, FMath::Cos(A) * 90.0f, 100.0f + FMath::Sin(A) * 110.0f), FVector(70, 4, 40),
				FRotator(Rng.FRandRange(-30.0f, 30.0f), 70.0f, FMath::RadiansToDegrees(A)), AMarsPropBuilder::ScaleRGB(Hull, 0.8f));
		}
		break;
	}
	default:
		break;
	}

	// The collapse: debris that comes down across this section's mouth once the objective is pulled (hidden until then).
	if (Index == CollapseSectionFor(Kind))
	{
		AddDebrisPile(Pivot, FVector(T + 95.0f, 0.0f, H * 0.45f), FVector(120.0f, W, H * 0.8f), Rng, true, TEXT("Collapse"));
	}
}

void AMarsWreck::BuildExterior(USceneComponent* Root, FRandomStream& Rng)
{
	using Sh = EMarsPropShape;
	const FLinearColor Hull = HullColor(Kind);
	const FLinearColor Accent = AccentColor(Kind);
	// Regolith drifted up against the hull (half-buried look) and an impact furrow behind the breach.
	for (const FMarsWreckSection& S : Sections)
	{
		for (int32 s = -1; s <= 1; s += 2)
		{
			bool bSideDoor = false;
			for (const FMarsWreckSection::FDoor& D : S.Doors)
			{
				bSideDoor |= D.Wall == (s < 0 ? 2 : 3);
			}
			if (bSideDoor)
			{
				continue; // a branch leaves on this side: no drift across its mouth
			}
			const FVector P = S.GeoFrame().TransformPosition(FVector(S.L * 0.5f, s * (S.W * 0.5f + WreckT + 40.0f), -30.0f));
			WkPart(Root, Sh::Sphere, P, FVector(S.L * 0.9f, 170.0f, 120.0f), S.Frame.Rotator(), WkRegolith);
		}
	}
	for (int32 f = 0; f < 6; ++f)
	{
		WkPart(Root, Sh::Box, FVector(-600.0f - f * 520.0f, Rng.FRandRange(-120.0f, 120.0f), -26.0f), FVector(560.0f, Rng.FRandRange(260.0f, 380.0f), 40.0f), FRotator(0, Rng.FRandRange(-6.0f, 6.0f), 0), AMarsPropBuilder::ScaleRGB(WkRegolith, 0.6f));
		WkPart(Root, Sh::Box, FVector(-600.0f - f * 520.0f, (f % 2 ? 1.0f : -1.0f) * 240.0f, -10.0f), FVector(400.0f, 90.0f, 60.0f), FRotator(0, Rng.FRandRange(-10.0f, 10.0f), 0), WkRegolith);
	}
	// Scattered hull plates and a few struts along the furrow.
	for (int32 d = 0; d < 9; ++d)
	{
		const FVector P(-500.0f - Rng.FRandRange(0.0f, 2800.0f), Rng.FRandRange(-700.0f, 700.0f), 0.0f);
		WkPart(Root, Sh::Box, P + FVector(0, 0, 8), FVector(Rng.FRandRange(60.0f, 220.0f), Rng.FRandRange(40.0f, 140.0f), 6.0f), FRotator(Rng.FRandRange(-12.0f, 12.0f), Rng.FRandRange(0.0f, 180.0f), Rng.FRandRange(-12.0f, 12.0f)),
			Rng.FRand() < 0.3f ? WkScorch : AMarsPropBuilder::ScaleRGB(Hull, 0.8f), 0.0f, true);
	}
	// Kind-specific silhouette pieces (what you see from the rover).
	if (Kind == EMarsWreckKind::Kestrel)
	{
		// Two solar wings torn off, a big dish on its rim, a snapped boom, the thruster cluster at the far end.
		for (int32 w = 0; w < 2; ++w)
		{
			USceneComponent* Wing = AMarsPropBuilder::AddPivot(Root, w ? FVector(200.0f, 1000.0f, 30.0f) : FVector(700.0f, -900.0f, 30.0f), FRotator(w ? 12.0f : -8.0f, w ? 120.0f : -25.0f, w ? 18.0f : -22.0f), NAME_None);
			for (int32 p = 0; p < 4; ++p)
			{
				WkPart(Wing, Sh::Box, FVector(p * 260.0f, 0, 0), FVector(250, 400, 5), FRotator::ZeroRotator, FLinearColor(0.05f, 0.08f, 0.18f), 0.0f, true);
				WkPart(Wing, Sh::Box, FVector(p * 260.0f, 0, 3), FVector(254, 404, 2), FRotator::ZeroRotator, FLinearColor(0.55f, 0.5f, 0.35f));
			}
			WkPart(Wing, Sh::Cylinder, FVector(500, 0, 6), FVector(12, 12, 1100), WkAlongX, WkPipe);
		}
		USceneComponent* Dish = AMarsPropBuilder::AddPivot(Root, FVector(1300.0f, -1250.0f, 160.0f), FRotator(70.0f, 30.0f, 0.0f), NAME_None);
		WkPart(Dish, Sh::Sphere, FVector::ZeroVector, FVector(360, 360, 90), FRotator::ZeroRotator, FLinearColor(0.75f, 0.75f, 0.73f), 0.0f, true);
		WkPart(Dish, Sh::Cylinder, FVector(0, 0, 70), FVector(10, 10, 140), FRotator::ZeroRotator, WkPipe);
		WkPart(Root, Sh::Cylinder, FVector(-300.0f, 520.0f, 30.0f), FVector(26, 26, 900), FRotator(84.0f, 30.0f, 0.0f), Accent, 0.0f, true);
		// Thruster cluster on the end of the wing-root module (no door there).
		for (int32 c = 0; c < 4; ++c)
		{
			WkPart(Root, Sh::Cone, FVector(2330.0f + (c % 2) * 70.0f, (c / 2) * 100.0f - 50.0f, 150.0f), FVector(70, 70, 90), FRotator(90.0f, 0, 0), WkScorch);
		}
	}
	else if (Kind == EMarsWreckKind::Meridian)
	{
		// Engine bells past the engine room, a bent landing leg, a tail fin, the separated nose section.
		const FTransform Eng = Sections.IsValidIndex(8) ? Sections[8].Frame : FTransform::Identity;
		const float EngL = Sections.IsValidIndex(8) ? Sections[8].L : 640.0f;
		for (int32 b = -1; b <= 1; ++b)
		{
			// Bell apex toward the ship, mouth facing aft (+X of the engine room).
			const FTransform Bell = FTransform(FRotator(90.0f, 0.0f, 0.0f), FVector(EngL + 150.0f, b * 170.0f, 150.0f)) * Eng;
			WkPart(Root, Sh::Cone, Bell.GetLocation(), FVector(170, 170, 220), Bell.Rotator(), WkScorch, 0.0f, true);
		}
		WkPart(Root, Sh::Cylinder, FVector(800.0f, -620.0f, 120.0f), FVector(26, 26, 420), FRotator(-55.0f, 20.0f, 0), WkPipe, 0.0f, true);
		WkPart(Root, Sh::Box, FVector(900.0f, -880.0f, 10.0f), FVector(120, 120, 14), FRotator(10.0f, 20.0f, 0), WkPanel, 0.0f, true);
		WkPart(Root, Sh::Box, FVector(300.0f, 0.0f, 495.0f), FVector(400, 14, 260), FRotator(0, 0, 8.0f), Hull, 0.0f, true);
		WkPart(Root, Sh::Box, FVector(300.0f, 0.0f, 545.0f), FVector(300, 15, 30), FRotator(0, 0, 8.0f), Accent);
		USceneComponent* Nose = AMarsPropBuilder::AddPivot(Root, FVector(-900.0f, 1400.0f, 120.0f), FRotator(6.0f, -35.0f, 20.0f), NAME_None);
		WkPart(Nose, Sh::Cylinder, FVector::ZeroVector, FVector(300, 300, 520), WkAlongX, Hull, 0.0f, true);
		WkPart(Nose, Sh::Cone, FVector(380, 0, 0), FVector(300, 300, 240), FRotator(-90.0f, 0, 0), Hull, 0.0f, true);
		WkPart(Nose, Sh::Box, FVector(-262, 0, 0), FVector(6, 280, 280), FRotator::ZeroRotator, WkScorch);
		WkPart(Nose, Sh::Box, FVector(120, 0, 152), FVector(160, 60, 6), FRotator::ZeroRotator, FLinearColor(0.05f, 0.07f, 0.1f));
	}
	else
	{
		// The other half of the tanker beyond the break, and spherical tanks thrown clear.
		USceneComponent* Half = AMarsPropBuilder::AddPivot(Root, FVector(-1200.0f, 1700.0f, 160.0f), FRotator(4.0f, 60.0f, -12.0f), NAME_None);
		WkPart(Half, Sh::Cylinder, FVector::ZeroVector, FVector(360, 360, 1300), WkAlongX, Hull, 0.0f, true);
		WkPart(Half, Sh::Box, FVector(-655, 0, 0), FVector(8, 330, 330), FRotator::ZeroRotator, WkScorch);
		for (int32 r = -2; r <= 2; ++r)
		{
			WkPart(Half, Sh::Cylinder, FVector(r * 250.0f, 0, 0), FVector(372, 372, 20), WkAlongX, AMarsPropBuilder::ScaleRGB(Hull, 0.75f));
		}
		WkPart(Half, Sh::Box, FVector(0, 0, 182), FVector(1100, 30, 6), FRotator::ZeroRotator, Accent);
		for (int32 t = 0; t < 3; ++t)
		{
			WkPart(Root, Sh::Sphere, FVector(400.0f + t * 700.0f, -1300.0f - t * 250.0f, 110.0f), FVector(240, 240, 240), FRotator::ZeroRotator, FLinearColor(0.7f, 0.68f, 0.62f), 0.0f, true);
			WkPart(Root, Sh::Box, FVector(400.0f + t * 700.0f, -1300.0f - t * 250.0f, 110.0f), FVector(250, 12, 12), FRotator(0, t * 40.0f, 0), Accent);
		}
	}
}

// ============================================================================
// Wreck: play
// ============================================================================

void AMarsWreck::BeginPlay()
{
	Super::BeginPlay();
	BuildLayout(Sections);
	Tags.AddUnique(KindTag(Kind));

	// Lights and lamp lenses (construction-script components: discover them by tag).
	Lights.Reset();
	LampMIDs.Reset();
	LightBase.Reset();
	LightMode.Reset();
	LightSeed.Reset();
	LampColor.Reset();
	TArray<UPointLightComponent*> FoundLights;
	GetComponents<UPointLightComponent>(FoundLights);
	for (UPointLightComponent* Light : FoundLights)
	{
		if (!Light->ComponentHasTag(TEXT("WreckLight")))
		{
			continue;
		}
		uint8 Mode = 1;
		for (int32 m = 1; m <= 5; ++m)
		{
			if (Light->ComponentHasTag(FName(*FString::Printf(TEXT("WLMode%d"), m))))
			{
				Mode = static_cast<uint8>(m);
			}
		}
		UMaterialInstanceDynamic* MID = nullptr;
		if (USceneComponent* Housing = Light->GetAttachParent())
		{
			TArray<USceneComponent*> HousingChildren;
			Housing->GetChildrenComponents(false, HousingChildren);
			for (USceneComponent* Child : HousingChildren)
			{
				if (UStaticMeshComponent* Lens = Cast<UStaticMeshComponent>(Child))
				{
					if (Lens->ComponentHasTag(TEXT("WreckLamp")))
					{
						MID = Cast<UMaterialInstanceDynamic>(Lens->GetMaterial(0));
					}
				}
			}
		}
		Lights.Add(Light);
		LampMIDs.Add(MID);
		LightBase.Add(Light->Intensity);
		LightMode.Add(Mode);
		LightSeed.Add(FMath::FRandRange(0.0f, 100.0f));
		LampColor.Add(Light->GetLightColor());
	}

	CollapseParts.Reset();
	CollapseSolid.Reset();
	TArray<UStaticMeshComponent*> Meshes;
	GetComponents<UStaticMeshComponent>(Meshes);
	FVector Sum = FVector::ZeroVector;
	for (UStaticMeshComponent* M : Meshes)
	{
		if (M->ComponentHasTag(TEXT("Collapse")))
		{
			CollapseParts.Add(M);
			CollapseSolid.Add(M->GetCollisionEnabled() != ECollisionEnabled::NoCollision);
			Sum += M->GetComponentLocation();
		}
	}
	CollapseCenter = CollapseParts.Num() > 0 ? Sum / CollapseParts.Num() : GetActorLocation();

	// Radiation: the core source, activated debris in the dead ends and outside.
	if (UMarsRadiationSystem* Rad = UMarsRadiationSystem::Get(this))
	{
		const int32 Core = CoreSectionFor(Kind);
		for (int32 i = 0; i < Sections.Num(); ++i)
		{
			const FMarsWreckSection& S = Sections[i];
			const FTransform G = S.GeoFrame() * GetActorTransform();
			if (i == Core)
			{
				if (Kind == EMarsWreckKind::Kestrel)
				{
					Rad->AddSource(this, G.TransformPosition(FVector(S.L * 0.45f, -S.W * 0.5f + 85.0f, 80.0f)), 280.0f, 1900.0f, TEXT("KESTREL RTG (CRACKED)"));
				}
				else if (Kind == EMarsWreckKind::Meridian)
				{
					Rad->AddSource(this, G.TransformPosition(FVector(S.L * 0.45f, -S.W * 0.5f + 115.0f, 130.0f)), 450.0f, 2400.0f, TEXT("MERIDIAN REACTOR"));
				}
				else
				{
					Rad->AddSource(this, G.TransformPosition(FVector(S.L * 0.5f, 0.0f, 100.0f)), 12.0f, 900.0f, TEXT("CONTAMINATED INFIRMARY"));
				}
			}
			else if (S.Type == FMarsWreckSection::EType::DeadEnd)
			{
				const bool bTank = Kind == EMarsWreckKind::Tethys;
				Rad->AddSource(this, G.TransformPosition(FVector(S.L * 0.55f, 0.0f, 120.0f)), bTank ? 220.0f : 30.0f, bTank ? 2000.0f : 1000.0f,
					bTank ? TEXT("TETHYS ISOTOPE TANK") : TEXT("ACTIVATED DEBRIS"));
			}
		}
		// Hot fragments thrown out along the furrow.
		Rad->AddSource(this, GetActorTransform().TransformPosition(FVector(-1500.0f, 400.0f, 40.0f)), 45.0f, 1500.0f, TEXT("HOT DEBRIS"));
	}

	bObjectiveTaken = false;
	if (const UMarsNarrativeDirector* Story = UMarsNarrativeDirector::Get(this))
	{
		bObjectiveTaken = Story->HasFired(ObjectiveEvent(Kind));
	}
	SetCollapsed(bObjectiveTaken);
	SpawnContents();
}

void AMarsWreck::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UMarsRadiationSystem* Rad = UMarsRadiationSystem::Get(this))
	{
		Rad->RemoveSourcesOf(this);
	}
	Super::EndPlay(EndPlayReason);
}

void AMarsWreck::SetCollapsed(bool bNewCollapsed)
{
	bCollapsed = bNewCollapsed;
	for (int32 i = 0; i < CollapseParts.Num(); ++i)
	{
		if (UStaticMeshComponent* M = CollapseParts[i])
		{
			const bool bSolid = CollapseSolid.IsValidIndex(i) && CollapseSolid[i];
			M->SetVisibility(bNewCollapsed);
			M->SetCollisionEnabled(bNewCollapsed && bSolid ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
		}
	}
}

void AMarsWreck::SpawnContents()
{
	UWorld* World = GetWorld();
	const FTransform WX = GetActorTransform();
	auto SectionXf = [&](int32 i, const FVector& Local, float Yaw) -> FTransform
	{
		if (!Sections.IsValidIndex(i))
		{
			return WX;
		}
		return FTransform(FRotator(0.0f, Yaw, 0.0f), Local) * Sections[i].GeoFrame() * WX;
	};

	// The objective, against the core's front wall, facing back into the room.
	const int32 Core = CoreSectionFor(Kind);
	if (Sections.IsValidIndex(Core))
	{
		const FMarsWreckSection& S = Sections[Core];
		const FTransform Xf = SectionXf(Core, FVector(S.L - 45.0f, 0.0f, 0.0f), 180.0f);
		if (AMarsWreckObjective* Obj = World->SpawnActorDeferred<AMarsWreckObjective>(AMarsWreckObjective::StaticClass(), Xf, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
		{
			Obj->Kind = Kind;
			Obj->Wreck = this;
			Obj->Tags.Add(FName(*(TEXT("OBJ_") + KindName(Kind))));
			Obj->FinishSpawning(Xf);
			if (bObjectiveTaken)
			{
				Obj->MarkTaken();
			}
			SpawnedContents.Add(Obj);
		}
	}

	// Audio logs: what is left of the people aboard.
	TArray<FWreckLog> Logs;
	switch (Kind)
	{
	case EMarsWreckKind::Kestrel:
		Logs.Add({ 2, FVector(260.0f, -40.0f, 30.0f), TEXT("KESTREL SERVICE CREW, LOCAL LOOP"), TEXT("TECH. J. ADEYEMI-ROSS"), 124.0f,
			{ TEXT("Adeyemi-Ross, servicing crew, KESTREL. Day nine of a four-day job. The de-orbit window keeps slipping."),
			  TEXT("Oversight wants every packet from Ares-Four routed through us before it goes home. Every one. Some of them get rewritten. I've seen the diffs."),
			  TEXT("Partridge says don't look. Partridge also hasn't slept since the platform started hearing the valley. Knocking, three per second. From the ground."),
			  TEXT("If we come down, we come down. Whoever finds this: tell Ares-Four the messages aren't from Earth.") } });
		Logs.Add({ 4, FVector(110.0f, 60.0f, 30.0f), TEXT("KESTREL, AFTER THE IMPACT"), TEXT("TECH. S. PARTRIDGE"), 102.0f,
			{ TEXT("Partridge. We're down. Adeyemi-Ross is in the sleep station. She isn't answering."),
			  TEXT("The RTG casing cracked on impact. The cable trunk is the only way to the transmitter bay, and the bay is hot."),
			  TEXT("Something keeps crouching at the end of the trunk. I know it isn't there. I keep looking anyway."),
			  TEXT("The cipher core's in the bay. If anyone pulls it, the bay dumps power and the trunk comes down. Use the maintenance trunk on the far side.") } });
		break;
	case EMarsWreckKind::Meridian:
		Logs.Add({ 4, FVector(300.0f, 60.0f, 30.0f), TEXT("MERIDIAN, FINAL APPROACH"), TEXT("PILOT T. BRANDT"), 112.0f,
			{ TEXT("Meridian, Brandt. Supply run nine. Landing burn in two minutes. Ares-Three isn't answering the beacon, so we're coming in on dead reckoning."),
			  TEXT("Cargo's the usual. Plus four sealed crates the Directorate loaded at the last minute. Manifest says instrumentation. They're warm."),
			  TEXT("Engine two is out. Engine two is out. Brace, brace, brace.") } });
		Logs.Add({ 5, FVector(200.0f, -60.0f, 30.0f), TEXT("MERIDIAN, DAY THREE AFTER"), TEXT("ENG. K. VOSS"), 96.0f,
			{ TEXT("Voss. Day three after the crash. Brandt didn't make it. Lindqvist and I are in the galley, it's the only room that holds pressure."),
			  TEXT("The reactor shield split. The waveguide's on the transceiver mount right beside it. The engine room's a furnace."),
			  TEXT("Lindqvist says something walks the keel trunk at night. I've decided it's the radiation. Hallucinations. It has to be."),
			  TEXT("If you came for parts: be quick in there. Really quick. And when the engine room goes dark, take the coolant trunk out.") } });
		break;
	case EMarsWreckKind::Tethys:
		Logs.Add({ 2, FVector(140.0f, 120.0f, 30.0f), TEXT("TETHYS, ENGINEERING"), TEXT("ENG. M. ODUYA"), 104.0f,
			{ TEXT("Oduya. The isotope tank is venting. I've closed what I can. It's not enough."),
			  TEXT("We broke apart at forty kilometres. Half the crew was in the other half."),
			  TEXT("Doc says stay out of this room. I'm staying in it. Somebody has to keep the valves shut.") } });
		Logs.Add({ 4, FVector(140.0f, 60.0f, 30.0f), TEXT("TETHYS, MEDICAL"), TEXT("DR. H. LINDGREN"), 140.0f,
			{ TEXT("Lindgren, ship's doctor. I've packed the cache: antitoxin, amifostine, iodide. Everything that wasn't on the manifest."),
			  TEXT("The order was to dump it on approach. I didn't. If you're reading this on Mars, you're sick. Take it."),
			  TEXT("The shapes in the corridor are a symptom. I've seen enough brains under the scanner to know. It helps to say it out loud. It's a symptom.") } });
		break;
	}
	for (int32 i = 0; i < Logs.Num(); ++i)
	{
		const FWreckLog& Log = Logs[i];
		const FTransform Xf = SectionXf(Log.Section, Log.Local, FMath::FRandRange(0.0f, 360.0f));
		if (AMarsAudioLog* A = World->SpawnActorDeferred<AMarsAudioLog>(AMarsAudioLog::StaticClass(), Xf, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
		{
			A->Title = Log.Title;
			A->Speaker = Log.Speaker;
			A->VoicePitchHz = Log.Pitch;
			A->Lines = Log.Lines;
			A->LogEvent = FName(*FString::Printf(TEXT("WreckLog_%s_%d"), *KindName(Kind), i + 1));
			A->Tags.Add(FName(*FString::Printf(TEXT("LOG_%s_%d"), *KindName(Kind), i + 1)));
			A->FinishSpawning(Xf);
			SpawnedContents.Add(A);
		}
	}

	// Emergency-egress mast outside the escape rupture (the way out once the corridor comes down).
	{
		FVector ExitAt = GetExitPoint();
		FHitResult Hit;
		if (World->LineTraceSingleByChannel(Hit, ExitAt + FVector(0, 0, 400.0f), ExitAt - FVector(0, 0, 2000.0f), ECC_WorldStatic))
		{
			ExitAt = Hit.ImpactPoint;
		}
		const FTransform Xf(FRotator(0.0f, GetActorRotation().Yaw, 0.0f), ExitAt + GetActorRotation().RotateVector(FVector(0.0f, 260.0f, 0.0f)));
		if (AMarsPropBuilder* Mast = World->SpawnActorDeferred<AMarsPropBuilder>(AMarsPropBuilder::StaticClass(), Xf, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
		{
			Mast->Kind = EMarsPropKind::SurveyBeaconMast;
			Mast->bCollision = true;
			Mast->Tint = FLinearColor(1.0f, 0.35f, 0.05f);
			Mast->Tags.Add(FName(*(TEXT("EXIT_") + KindName(Kind))));
			Mast->FinishSpawning(Xf);
			SpawnedContents.Add(Mast);
		}
	}

	// MERIDIAN's galley med cabinet (a reward for searching the side rooms).
	if (Kind == EMarsWreckKind::Meridian && Sections.IsValidIndex(5))
	{
		const FTransform Xf = SectionXf(5, FVector(Sections[5].L - 60.0f, -Sections[5].W * 0.5f + 40.0f, 0.0f), 90.0f);
		if (AMarsStorageLocker* Locker = World->SpawnActorDeferred<AMarsStorageLocker>(AMarsStorageLocker::StaticClass(), Xf, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
		{
			Locker->PropKind = EMarsPropKind::MedCabinet;
			Locker->StationName = TEXT("MERIDIAN GALLEY MED CABINET");
			Locker->Contents = { { EMarsItemType::NeuroAntitoxin, 1 }, { EMarsItemType::IodinePills, 1 }, { EMarsItemType::FoodRation, 1 } };
			Locker->LogTitle = TEXT("NOTE TAPED INSIDE THE DOOR");
			Locker->LogText = TEXT("Voss - I took two antitoxin. The rest is for whoever comes. Don't go into the engine room without a reason. - L.");
			Locker->Tags.Add(TEXT("MERIDIAN_MED"));
			Locker->FinishSpawning(Xf);
			SpawnedContents.Add(Locker);
		}
	}
}

void AMarsWreck::OnObjectiveTaken(AMarsCharacter* By)
{
	if (bObjectiveTaken)
	{
		return;
	}
	bObjectiveTaken = true;
	SurgeTime = 5.0f;
	SpikeTime = 45.0f;
	bCollapsePending = CollapseParts.Num() > 0;
	if (UMarsRadiationSystem* Rad = UMarsRadiationSystem::Get(this))
	{
		Rad->SetSourceScale(this, 1.8f);
	}
	UMarsNarrativeDirector::Report(this, ObjectiveEvent(Kind));
	if (UMarsNarrativeDirector* Story = UMarsNarrativeDirector::Get(this))
	{
		Story->ForceEncounter();
	}
	if (By)
	{
		if (UMarsAudioManager* Audio = By->GetAudioManager())
		{
			Audio->PlayBreachAlarm();
			Audio->PlayHullGroan(GetObjectivePoint(), 1.0f);
		}
		if (UPlayerBiometricsComponent* Bio = By->GetBiometrics())
		{
			Bio->NotifyStartle(0.35f);
		}
	}
	if (UAriaSubsystem* Aria = GetWorld()->GetSubsystem<UAriaSubsystem>())
	{
		switch (Kind)
		{
		case EMarsWreckKind::Kestrel:
			Aria->SayHint(TEXT("Got it. That's the cipher core. And the bay just dumped its power into the RTG. Listen, the trunk you came through is coming down. Don't go back that way. Maintenance trunk, far side of the bay. Crouch and go."));
			break;
		case EMarsWreckKind::Meridian:
			Aria->SayHint(TEXT("Waveguide's free. Now the reactor's spiking and the engine access is folding in. Coolant trunk, left side of the engine room. It comes out through the engine bell. Move, love."));
			break;
		case EMarsWreckKind::Tethys:
			Aria->SayHint(TEXT("Cache is yours. And the pump trunk just came down behind you. The break is your way out, through the side door. Go."));
			break;
		}
	}
	MarsHints::Trigger(this, TEXT("WreckCollapse"), false); // A.R.I.A. just named the way out
}

void AMarsWreck::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	Time += DeltaTime;
	SurgeTime = FMath::Max(SurgeTime - DeltaTime, 0.0f);
	if (SpikeTime > 0.0f)
	{
		SpikeTime -= DeltaTime;
		if (SpikeTime <= 0.0f)
		{
			if (UMarsRadiationSystem* Rad = UMarsRadiationSystem::Get(this))
			{
				Rad->SetSourceScale(this, 1.15f); // it never settles back quite where it was
			}
		}
	}
	UpdatePlayer(DeltaTime);
	UpdateLights(DeltaTime);
}

void AMarsWreck::UpdatePlayer(float DeltaTime)
{
	PlayerCheck -= DeltaTime;
	if (PlayerCheck > 0.0f)
	{
		return;
	}
	PlayerCheck = 0.25f;
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	AMarsCharacter* C = PC ? Cast<AMarsCharacter>(PC->GetPawn()) : nullptr;

	// A wreck stays off the compass until it is found: KESTREL on the Observation Deck scanner, MERIDIAN by A.R.I.A.
	// on Sol 10, TETHYS by the A.R.I.A. Core intercept (or walking right into one).
	if (C && !bBeaconKnown)
	{
		const UMarsNarrativeDirector* Story = UMarsNarrativeDirector::Get(this);
		const bool bLocated = (Story && (Story->HasFired(FName(*(TEXT("Located_") + KindName(Kind)))) || Story->HasFired(EntryEvent(Kind))));
		if (bLocated)
		{
			const FName BeaconTag(*(TEXT("BEACON_") + KindName(Kind)));
			for (TActorIterator<ASurfaceBeacon> It(GetWorld()); It; ++It)
			{
				if (It->ActorHasTag(BeaconTag))
				{
					C->RegisterBeacon(*It);
				}
			}
			bBeaconKnown = true;
		}
	}

	const bool bNear = C && FVector::Dist2D(C->GetActorLocation(), GetActorLocation()) < 6000.0f;
	const bool bInside = bNear && IsInside(C->GetActorLocation());
	if (bInside && !bPlayerInside)
	{
		const FName Entry = EntryEvent(Kind);
		const UMarsNarrativeDirector* Story = UMarsNarrativeDirector::Get(this);
		const bool bFirst = !Story || !Story->HasFired(Entry);
		UMarsNarrativeDirector::Report(this, Entry);
		MarsHints::Trigger(this, TEXT("Wreck"), false); // her wreck-specific intro below does the talking
		if (bFirst)
		{
			if (UAriaSubsystem* Aria = GetWorld()->GetSubsystem<UAriaSubsystem>())
			{
				switch (Kind)
				{
				case EMarsWreckKind::Kestrel:
					Aria->SayScripted(TEXT("KESTREL. Directorate surveillance platform, SV-7. On paper it burned up two years ago. On paper. Watch the deck, it's buckled. And the counter's going to climb the deeper you go."));
					break;
				case EMarsWreckKind::Meridian:
					Aria->SayScripted(TEXT("This is the Meridian. Ares-Three's supply ship. She came down hard, and they told us nobody was aboard. Somebody was. Keep talking to me in there, okay?"));
					break;
				case EMarsWreckKind::Tethys:
					Aria->SayScripted(TEXT("Tethys. A tanker. She broke in half on the way down. There's an isotope tank in here somewhere, and it's leaking. Find the medical cache and don't go sightseeing."));
					break;
				}
			}
		}
		bWasInsideEver = true;
	}
	if (!bInside && bPlayerInside && bObjectiveTaken)
	{
		UMarsNarrativeDirector::Report(this, EscapeEvent(Kind));
		if (AMarsGameMode* GM = GetWorld()->GetAuthGameMode<AMarsGameMode>())
		{
			GM->RequestCheckpoint(FString::Printf(TEXT("OUT OF %s"), *KindName(Kind)));
		}
	}
	bPlayerInside = bInside;

	// The collapse waits until you are clear of it - it never comes down on top of you.
	if (bCollapsePending && C && FVector::Dist(C->GetActorLocation(), CollapseCenter) > 650.0f)
	{
		bCollapsePending = false;
		SetCollapsed(true);
		if (UMarsAudioManager* Audio = C->GetAudioManager())
		{
			Audio->PlayHullGroan(CollapseCenter, 1.0f);
			Audio->PlayDoorSlam(CollapseCenter);
		}
		for (int32 s = 0; s < 4; ++s)
		{
			AMarsImpactFX::Spawn(GetWorld(), CollapseCenter + FVector(FMath::FRandRange(-80.0f, 80.0f), FMath::FRandRange(-80.0f, 80.0f), 60.0f), FVector::UpVector, EMarsImpactType::Regolith);
		}
		if (UPlayerBiometricsComponent* Bio = C->GetBiometrics())
		{
			Bio->NotifyStartle(0.25f);
		}
	}

	// Inside: the hull talks. Creaks, settling groans, something dripping in the dark.
	if (bInside && C)
	{
		CreakTimer -= 0.25f;
		if (CreakTimer <= 0.0f)
		{
			CreakTimer = FMath::FRandRange(9.0f, 22.0f) * (bObjectiveTaken ? 0.5f : 1.0f);
			if (UMarsAudioManager* Audio = C->GetAudioManager())
			{
				const FVector Where = C->GetActorLocation() + FRotator(0.0f, FMath::FRandRange(0.0f, 360.0f), 0.0f).Vector() * FMath::FRandRange(300.0f, 900.0f);
				Audio->PlayHullGroan(Where, FMath::FRandRange(0.35f, 0.8f));
			}
		}
	}
}

void AMarsWreck::UpdateLights(float DeltaTime)
{
	const APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Pawn || FVector::Dist2D(Pawn->GetActorLocation(), GetActorLocation()) > 9000.0f)
	{
		return;
	}
	for (int32 i = 0; i < Lights.Num(); ++i)
	{
		UPointLightComponent* Light = Lights[i];
		if (!Light)
		{
			continue;
		}
		uint8 Mode = LightMode[i];
		if (bObjectiveTaken && (Mode == 1 || Mode == 2 || Mode == 4))
		{
			Mode = 3; // after the surge: everything on emergency strobes
		}
		const float Seed = LightSeed[i];
		float V = 1.0f;
		switch (Mode)
		{
		case 1: V = 0.92f + 0.08f * FMath::Sin(Time * 0.7f + Seed); break;
		case 2:
		{
			const float N = FMath::PerlinNoise1D(Time * 6.5f + Seed * 13.0f);
			V = N > -0.22f ? 0.85f + 0.15f * FMath::Sin(Time * 90.0f) : 0.06f;
			break;
		}
		case 3:
		{
			const float Pulse = FMath::Pow(FMath::Max(FMath::Sin(Time * 3.6f + Seed), 0.0f), 6.0f);
			V = 0.08f + 1.5f * Pulse;
			break;
		}
		case 4:
		{
			const float N = FMath::PerlinNoise1D(Time * 2.1f + Seed * 7.0f);
			V = N > 0.3f ? (FMath::Frac(Time * 15.0f + Seed) < 0.5f ? 1.0f : 0.15f) : 0.3f;
			break;
		}
		case 5: V = 0.75f + 0.25f * FMath::Sin(Time * 1.7f + Seed) + (SpikeTime > 0.0f ? 0.5f : 0.0f); break;
		default: break;
		}
		if (SurgeTime > 3.8f)
		{
			V = Mode == 5 ? 2.5f : 0.0f; // the dump: black, except the core flaring
		}
		else if (SurgeTime > 0.0f)
		{
			V *= FMath::Frac(Time * 9.0f) < 0.5f ? 1.4f : 0.0f;
		}
		Light->SetIntensity(LightBase[i] * V);
		if (UMaterialInstanceDynamic* MID = LampMIDs[i])
		{
			MID->SetVectorParameterValue(TEXT("EmissiveColor"), LampColor[i] * (4.0f * FMath::Max(V, 0.05f)));
		}
	}
}

// ============================================================================
// Objective
// ============================================================================

AMarsWreckObjective::AMarsWreckObjective()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.05f;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

FString AMarsWreckObjective::ObjectiveName() const
{
	switch (Kind)
	{
	case EMarsWreckKind::Meridian: return TEXT("WAVEGUIDE + CRYO-PUMP");
	case EMarsWreckKind::Tethys:   return TEXT("MEDICAL CACHE");
	default:                       return TEXT("CIPHER CORE");
	}
}

void AMarsWreckObjective::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	using Sh = EMarsPropShape;
	USceneComponent* R = GetRootComponent();
	GlowParts.Reset();
	const FLinearColor Frame(0.2f, 0.2f, 0.21f), Steel(0.45f, 0.45f, 0.46f), Dark(0.06f, 0.06f, 0.065f);
	// A console / mount standing on the deck, front faces +X.
	WkPart(R, Sh::Box, FVector(-10, 0, 60), FVector(50, 110, 120), FRotator::ZeroRotator, Frame, 0.0f, true);
	WkPart(R, Sh::Box, FVector(16, 0, 122), FVector(36, 112, 8), FRotator(-14, 0, 0), Steel);
	WkPart(R, Sh::Box, FVector(15.5f, 0, 30), FVector(1, 100, 4), FRotator::ZeroRotator, WkHazard);
	Payload = AMarsPropBuilder::AddPivot(R, FVector(18, 0, 80), FRotator::ZeroRotator, NAME_None);
	switch (Kind)
	{
	case EMarsWreckKind::Meridian:
		WkPart(Payload, Sh::Box, FVector(0, 0, 0), FVector(30, 70, 26), FRotator::ZeroRotator, FLinearColor(0.72f, 0.55f, 0.2f));
		WkPart(Payload, Sh::Cylinder, FVector(4, -30, 0), FVector(22, 22, 40), WkAlongX, Steel);
		WkPart(Payload, Sh::Cylinder, FVector(4, 30, 4), FVector(16, 16, 50), FRotator(0, 0, 0), FLinearColor(0.75f, 0.75f, 0.78f));
		GlowParts.Add(WkPart(Payload, Sh::Box, FVector(16, 0, 6), FVector(1, 30, 6), FRotator::ZeroRotator, FLinearColor(0.2f, 0.9f, 0.4f), 3.0f));
		break;
	case EMarsWreckKind::Tethys:
		WkPart(Payload, Sh::Box, FVector(0, 0, 0), FVector(34, 80, 40), FRotator::ZeroRotator, FLinearColor(0.85f, 0.85f, 0.82f));
		WkPart(Payload, Sh::Box, FVector(17.5f, 0, 0), FVector(1, 10, 30), FRotator::ZeroRotator, FLinearColor(0.85f, 0.1f, 0.08f), 2.0f);
		WkPart(Payload, Sh::Box, FVector(17.5f, 0, 0), FVector(1, 30, 10), FRotator::ZeroRotator, FLinearColor(0.85f, 0.1f, 0.08f), 2.0f);
		WkPart(Payload, Sh::Box, FVector(0, 0, 22), FVector(10, 40, 4), FRotator::ZeroRotator, Dark);
		GlowParts.Add(WkPart(Payload, Sh::Box, FVector(17.5f, 30, 14), FVector(1, 6, 4), FRotator::ZeroRotator, FLinearColor(0.2f, 0.9f, 0.4f), 3.0f));
		break;
	default:
		// The cipher core: a sealed cartridge with a lattice of status lights, seated in a cradle.
		WkPart(Payload, Sh::Box, FVector(0, 0, 0), FVector(26, 60, 36), FRotator::ZeroRotator, FLinearColor(0.12f, 0.13f, 0.16f));
		for (int32 g = 0; g < 6; ++g)
		{
			GlowParts.Add(WkPart(Payload, Sh::Box, FVector(13.5f, -22.0f + g * 9.0f, 6), FVector(1, 5, 5), FRotator::ZeroRotator, FLinearColor(0.25f, 0.55f, 1.0f), 4.0f));
		}
		WkPart(Payload, Sh::Box, FVector(0, 0, -20), FVector(30, 70, 6), FRotator::ZeroRotator, Steel);
		break;
	}
	// Cable bundle feeding the mount.
	WkPart(R, Sh::Cylinder, FVector(-30, 40, 160), FVector(8, 8, 120), FRotator::ZeroRotator, WkCable);
}

void AMarsWreckObjective::MarkTaken()
{
	bTaken = true;
	if (Payload)
	{
		Payload->SetVisibility(false, true);
	}
}

void AMarsWreckObjective::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	Time += DeltaTime;
	if (!bTaken && GetWorld()->GetTimeSeconds() - LastHold > 0.3)
	{
		Progress = FMath::Max(Progress - DeltaTime * 0.5f, 0.0f);
	}
	if (!bTaken)
	{
		for (int32 g = 0; g < GlowParts.Num(); ++g)
		{
			if (UMaterialInstanceDynamic* MID = GlowParts[g] ? Cast<UMaterialInstanceDynamic>(GlowParts[g]->GetMaterial(0)) : nullptr)
			{
				const float On = FMath::Frac(Time * 1.3f + g * 0.17f) < 0.6f ? 1.0f : 0.2f;
				MID->SetScalarParameterValue(TEXT("EmissiveStrength"), On);
				MID->SetVectorParameterValue(TEXT("EmissiveColor"), FLinearColor(0.25f, 0.55f, 1.0f) * (4.0f * On));
			}
		}
	}
	if (Progress > 0.0f && !bTaken)
	{
		SparkTimer -= DeltaTime;
		if (SparkTimer <= 0.0f)
		{
			SparkTimer = FMath::FRandRange(0.35f, 0.9f);
			AMarsImpactFX::Spawn(GetWorld(), GetActorTransform().TransformPosition(FVector(30, FMath::FRandRange(-40.0f, 40.0f), 90)), GetActorForwardVector(), EMarsImpactType::Metal);
		}
	}
}

void AMarsWreckObjective::Interact_Implementation(AMarsCharacter* C)
{
	if (C && bTaken)
	{
		C->ShowNotification(FText::FromString(FString::Printf(TEXT("%s: REMOVED"), *ObjectiveName())), 2.0f);
	}
}

void AMarsWreckObjective::InteractHold_Implementation(AMarsCharacter* C, float DeltaSeconds)
{
	if (!C || bTaken)
	{
		return;
	}
	LastHold = GetWorld()->GetTimeSeconds();
	Progress += DeltaSeconds / HoldSeconds();
	if (Progress < 1.0f)
	{
		return;
	}
	MarkTaken();
	UMarsInventoryComponent* Inv = C->GetInventory();
	FString Got;
	switch (Kind)
	{
	case EMarsWreckKind::Meridian:
		if (Inv) { Inv->AddItem(EMarsItemType::SpareParts, 2); Inv->AddItem(EMarsItemType::O2Canister, 1); }
		Got = TEXT("+2 SPARE PARTS (WAVEGUIDE, CRYO-PUMP)  +1 O2 CANISTER");
		break;
	case EMarsWreckKind::Tethys:
		if (Inv)
		{
			Inv->AddItem(EMarsItemType::NeuroAntitoxin, 2);
			Inv->AddItem(EMarsItemType::Amifostine, 2);
			Inv->AddItem(EMarsItemType::IodinePills, 1);
			Inv->AddItem(EMarsItemType::MethyleneBlueCartridge, 1);
		}
		Got = TEXT("+2 NEURO-ANTITOXIN  +2 AMIFOSTINE  +1 IODIDE  +1 METHYLENE BLUE");
		break;
	default:
		if (Inv) { Inv->AddItem(EMarsItemType::QuantumTransistor, 1); Inv->AddItem(EMarsItemType::SpareParts, 1); }
		Got = TEXT("CIPHER CORE (KEY TABLES)  +1 QUANTUM TRANSISTOR  +1 SPARE PARTS");
		break;
	}
	C->ShowNotification(FText::FromString(Got), 4.0f);
	if (Wreck)
	{
		Wreck->OnObjectiveTaken(C);
	}
	else
	{
		UMarsNarrativeDirector::Report(this, AMarsWreck::ObjectiveEvent(Kind));
	}
}

FText AMarsWreckObjective::GetInteractionPrompt_Implementation(AMarsCharacter* C) const
{
	if (bTaken)
	{
		return FText::FromString(FString::Printf(TEXT("%s (removed)"), *ObjectiveName()));
	}
	if (Progress > 0.0f)
	{
		return FText::FromString(FString::Printf(TEXT("[Hold E] Working the %s free... %d %%"), *ObjectiveName(), FMath::RoundToInt(Progress * 100.0f)));
	}
	return FText::FromString(FString::Printf(TEXT("[Hold E] Pull the %s"), *ObjectiveName()));
}
