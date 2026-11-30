#pragma once

#include "CoreMinimal.h"
#include "Math/RandomStream.h"
#include "MarsFlora.generated.h"

class USceneComponent;
class UProceduralMeshComponent;

/** Plants grown on Ares-IV: crops for the hydroponic racks, flowers and greenery for the living spaces. */
UENUM(BlueprintType)
enum class EMarsFlora : uint8
{
	Lettuce,      // butterhead rosette, ruffled cupped leaves (some red-leaf)
	Basil,        // paired glossy leaves up a square stem
	DwarfTomato,  // compound leaves, trusses of fruit, yellow star flowers
	Zinnia,       // the first flower grown in orbit: layered petals around a gold disc
	Marigold,     // ruffled pom-poms over feathery leaves
	Nasturtium,   // round shield leaves on long stalks, trumpet flowers
	Sunflower,    // dwarf sunflower: heart leaves, seed spiral
	Fern,         // arching fronds of paired leaflets
	Orchid,       // broad glossy leaves, an arching spike of blooms
	Wheat         // dwarf wheat: blades and bearded ears
};

/**
 * Builds detailed plants as procedural geometry: curved leaves with a width profile, a midrib and side
 * veins, layered petals, tapered stems, fruit and substrate. Everything one actor grows goes into ONE
 * procedural mesh: colour is per vertex (M_PS1_Surface's UseVertexColor), and sections only split by
 * surface finish (matte leaf, glossy leaf, petal, fruit, soil), so a full hydroponic rack is a handful of
 * draw calls. Geometry is indexed and smooth-shaded; leaves and petals are double-sided.
 *
 * Plants are grown at BeginPlay into a transient mesh (they are never saved into the map): call it from
 * BeginPlay, not OnConstruction.
 *
 * Usage: FMarsFloraBuilder Flora(Root, Seed); Flora.AddPlant(...); ...; Flora.Commit();
 */
class MARSSURVIVAL_API FMarsFloraBuilder
{
public:
	FMarsFloraBuilder(USceneComponent* InParent, int32 Seed);

	/** One plant standing at Base (parent space, cm). YawDeg < 0 picks a random facing. */
	void AddPlant(EMarsFlora Species, const FVector& Base, float Scale = 1.0f, float YawDeg = -1.0f);

	/** Potting mix with perlite specks, round (pots) or rectangular (beds and troughs). */
	void AddSoil(const FVector& Center, float Radius);
	void AddSoilBed(const FVector& Center, const FVector2D& Size);

	/** Hydroponic net cup in a tray: rim, rockwool plug, clay pebbles. The plant goes at Base. */
	void AddNetCup(const FVector& Base, float Scale = 1.0f);

	/** Creates the mesh under the parent. Returns null when nothing was added. */
	UProceduralMeshComponent* Commit();

	int32 GetTriangleCount() const;

	/** Crop mix for a hydroponic tray tier (0 bottom .. 2 top). */
	static EMarsFlora CropForTier(int32 Tier, int32 Index);

private:
	enum class EFinish : uint8 { Leaf, Glossy, Petal, Fruit, Soil, Count };

	struct FSection
	{
		TArray<FVector> V;
		TArray<int32> T;
		TArray<FVector> N;
		TArray<FLinearColor> C;
	};

	enum class EProfile : uint8 { Ovate, Lance, Petal, Heart, Strap };

	struct FLeafSpec
	{
		float Length = 8.0f;
		float Width = 4.0f;
		float Lift = 0.2f;       // early upward curve
		float Droop = 0.4f;      // bend down toward the tip
		float Cup = 0.2f;        // edges raised above the midrib (fraction of width)
		float Ruffle = 0.0f;     // wavy margin
		int32 VeinPairs = 3;
		bool bVeins = true;
		EProfile Profile = EProfile::Ovate;
		FLinearColor Color = FLinearColor(0.18f, 0.45f, 0.12f);
		FLinearColor Vein = FLinearColor(0.6f, 0.8f, 0.4f);
		EFinish Finish = EFinish::Leaf;
	};

	struct FPetalLayer
	{
		int32 Count = 12;
		float Length = 3.0f;
		float Width = 1.4f;
		float TiltDeg = 10.0f;   // 0 = flat out, 90 = straight up the facing axis
		FLinearColor Color = FLinearColor::White;
		float Ruffle = 0.0f;
		EProfile Profile = EProfile::Petal;
	};

	FSection& Sec(EFinish Finish) { return Sections[static_cast<int32>(Finish)]; }
	static int32 Vert(FSection& S, const FVector& P, const FVector& N, const FLinearColor& C);
	/** Triangle over existing vertices, wound so its front face looks toward Facing. */
	static void TriIdx(FSection& S, int32 A, int32 B, int32 C, const FVector& Facing);
	static void QuadIdx(FSection& S, int32 A, int32 B, int32 C, int32 D, const FVector& Facing);
	/** A flat quad with its own vertices (one side, or both). */
	void FlatQuad(EFinish Finish, const FVector& A, const FVector& B, const FVector& C, const FVector& D, const FVector& Facing, const FLinearColor& Color, bool bTwoSided);

	void Leaf(const FVector& Base, const FVector& Dir, const FVector& NormalHint, const FLeafSpec& Spec);
	void Strip(const FVector& From, const FVector& To, const FVector& Normal, float Width, const FLinearColor& Color, bool bTwoSided = false);
	void Tube(const TArray<FVector>& Spine, float R0, float R1, const FLinearColor& Color, int32 Sides = 5);
	void Blob(const FVector& Center, const FVector& Radii, const FQuat& Rot, const FLinearColor& Color, EFinish Finish = EFinish::Fruit, int32 Seg = 6);
	void Disc(const FVector& Center, const FVector& Normal, float Radius, const FLinearColor& Color, float Dome = 0.0f, int32 Seg = 10, EFinish Finish = EFinish::Leaf);
	void BoxPart(const FVector& Center, const FVector& Size, const FQuat& Rot, const FLinearColor& Color, EFinish Finish = EFinish::Soil);
	void FlowerHead(const FVector& Center, const FVector& Facing, float DiscRadius, const FLinearColor& DiscColor, const TArray<FPetalLayer>& Layers);

	void Lettuce(const FVector& B, float S, float Yaw);
	void Basil(const FVector& B, float S, float Yaw);
	void DwarfTomato(const FVector& B, float S, float Yaw);
	void Zinnia(const FVector& B, float S, float Yaw);
	void Marigold(const FVector& B, float S, float Yaw);
	void Nasturtium(const FVector& B, float S, float Yaw);
	void Sunflower(const FVector& B, float S, float Yaw);
	void Fern(const FVector& B, float S, float Yaw);
	void Orchid(const FVector& B, float S, float Yaw);
	void Wheat(const FVector& B, float S, float Yaw);

	float Rand(float Lo, float Hi) { return Rng.FRandRange(Lo, Hi); }

	USceneComponent* Parent = nullptr;
	FRandomStream Rng;
	FSection Sections[static_cast<int32>(EFinish::Count)];
};
