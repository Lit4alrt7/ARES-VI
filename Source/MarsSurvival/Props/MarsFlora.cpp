#include "Props/MarsFlora.h"

#include "Props/MarsPropBuilder.h"
#include "MarsSurvival.h"
#include "ProceduralMeshComponent.h"
#include "Components/SceneComponent.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace
{
	const FVector FloraUp = FVector::UpVector;

	FVector FloraHoriz(float YawDeg)
	{
		const float R = FMath::DegreesToRadians(YawDeg);
		return FVector(FMath::Cos(R), FMath::Sin(R), 0.0f);
	}

	/** Direction tilted TiltDeg away from straight up, toward Horiz. */
	FVector FloraTilt(const FVector& Horiz, float TiltDeg)
	{
		const float R = FMath::DegreesToRadians(TiltDeg);
		return (Horiz * FMath::Sin(R) + FloraUp * FMath::Cos(R)).GetSafeNormal();
	}

	void FloraBasis(const FVector& N, FVector& A, FVector& B)
	{
		const FVector Ref = FMath::Abs(N.Z) < 0.9f ? FloraUp : FVector::ForwardVector;
		A = FVector::CrossProduct(N, Ref).GetSafeNormal();
		B = FVector::CrossProduct(N, A).GetSafeNormal();
	}

	/** Leaf / petal outline: half-width (0..1) along the blade, t = 0 at the base, 1 at the tip. */
	float FloraWidthRaw(int32 Profile, float T)
	{
		switch (Profile)
		{
		case 1: // lanceolate. Sin(PI) is a hair below zero in float, and Pow(negative, 1.4) is NaN: clamp first.
			return FMath::Pow(FMath::Max(FMath::Sin(PI * FMath::Pow(T, 0.9f)), 0.0f), 1.4f);
		case 2: // petal: narrow claw, broad rounded tip
			return FMath::Sqrt(FMath::Max(T, 0.0f)) * FMath::Sqrt(FMath::Max(1.0f - FMath::Pow(T, 6.0f), 0.0f));
		case 3: // heart: broad at the base
			return (T < 0.06f ? T / 0.06f * 0.6f : 1.0f) * FMath::Sin(PI * (0.3f + 0.7f * T));
		case 4: // strap (grass blade)
			return (1.0f - FMath::Pow(T, 1.6f)) * FMath::Min(1.0f, T * 10.0f);
		default: // ovate, with a short stalk
		{
			const float W = FMath::Sin(PI * FMath::Pow(T, 0.85f));
			return T < 0.1f ? FMath::Min(W, 0.12f) : W;
		}
		}
	}

	float FloraWidth(int32 Profile, float T)
	{
		const float W = FloraWidthRaw(Profile, FMath::Clamp(T, 0.0f, 1.0f));
		return FMath::IsFinite(W) ? FMath::Max(W, 0.0f) : 0.0f;
	}

	/** Point on a polyline by fraction of its point count (good enough for evenly spaced spines). */
	FVector FloraAlong(const TArray<FVector>& Spine, float F)
	{
		if (Spine.Num() == 0)
		{
			return FVector::ZeroVector;
		}
		const float X = FMath::Clamp(F, 0.0f, 1.0f) * (Spine.Num() - 1);
		const int32 I = FMath::Min(FMath::FloorToInt(X), Spine.Num() - 2);
		if (I < 0)
		{
			return Spine[0];
		}
		return FMath::Lerp(Spine[I], Spine[I + 1], X - I);
	}

	FVector FloraTangent(const TArray<FVector>& Spine, float F)
	{
		return (FloraAlong(Spine, FMath::Min(F + 0.05f, 1.0f)) - FloraAlong(Spine, FMath::Max(F - 0.05f, 0.0f))).GetSafeNormal();
	}

	struct FFloraFinishInfo { float Roughness; float Specular; };
	const FFloraFinishInfo FloraFinishes[] =
	{
		{ 0.62f, 0.28f },  // Leaf
		{ 0.30f, 0.55f },  // Glossy
		{ 0.72f, 0.22f },  // Petal
		{ 0.24f, 0.62f },  // Fruit
		{ 0.96f, 0.08f },  // Soil
	};
}

FMarsFloraBuilder::FMarsFloraBuilder(USceneComponent* InParent, int32 Seed)
	: Parent(InParent)
{
	Rng.Initialize(Seed);
}

// ----------------------------------------------------------------------------
// Geometry primitives
// ----------------------------------------------------------------------------

int32 FMarsFloraBuilder::Vert(FSection& S, const FVector& P, const FVector& N, const FLinearColor& C)
{
	S.N.Add(N);
	S.C.Add(C);
	return S.V.Add(P);
}

void FMarsFloraBuilder::TriIdx(FSection& S, int32 A, int32 B, int32 C, const FVector& Facing)
{
	const FVector Cr = FVector::CrossProduct(S.V[B] - S.V[A], S.V[C] - S.V[A]);
	if (Cr.SizeSquared() < 1.0e-8)
	{
		return;
	}
	// Unreal draws the face whose (B-A)x(C-A) points AWAY from the viewer (see the terrain mesh).
	if (FVector::DotProduct(Cr, Facing) > 0.0)
	{
		Swap(B, C);
	}
	S.T.Add(A);
	S.T.Add(B);
	S.T.Add(C);
}

void FMarsFloraBuilder::QuadIdx(FSection& S, int32 A, int32 B, int32 C, int32 D, const FVector& Facing)
{
	TriIdx(S, A, B, C, Facing);
	TriIdx(S, A, C, D, Facing);
}

void FMarsFloraBuilder::FlatQuad(EFinish Finish, const FVector& A, const FVector& B, const FVector& C, const FVector& D, const FVector& Facing, const FLinearColor& Color, bool bTwoSided)
{
	FSection& S = Sec(Finish);
	FVector N = FVector::CrossProduct(B - A, D - A).GetSafeNormal();
	if (N.IsNearlyZero())
	{
		N = Facing.GetSafeNormal();
	}
	if (FVector::DotProduct(N, Facing) < 0.0)
	{
		N = -N;
	}
	for (int32 Side = 0; Side < (bTwoSided ? 2 : 1); ++Side)
	{
		const FVector Nrm = Side == 0 ? N : -N;
		const int32 I0 = Vert(S, A, Nrm, Color);
		const int32 I1 = Vert(S, B, Nrm, Color);
		const int32 I2 = Vert(S, C, Nrm, Color);
		const int32 I3 = Vert(S, D, Nrm, Color);
		QuadIdx(S, I0, I1, I2, I3, Nrm);
	}
}

void FMarsFloraBuilder::Strip(const FVector& From, const FVector& To, const FVector& Normal, float Width, const FLinearColor& Color, bool bTwoSided)
{
	const FVector Along = To - From;
	FVector Side = FVector::CrossProduct(Normal, Along).GetSafeNormal();
	if (Side.IsNearlyZero())
	{
		Side = FVector::CrossProduct(FloraUp, Along).GetSafeNormal();
	}
	const FVector H = Side * (Width * 0.5f);
	FlatQuad(EFinish::Leaf, From - H, From + H, To + H, To - H, Normal, Color, bTwoSided);
}

void FMarsFloraBuilder::Leaf(const FVector& Base, const FVector& DirIn, const FVector& Hint, const FLeafSpec& L)
{
	const FVector Dir = DirIn.GetSafeNormal();
	FVector Side = FVector::CrossProduct(Hint, Dir).GetSafeNormal();
	if (Side.IsNearlyZero())
	{
		Side = FVector::CrossProduct(FloraUp, Dir).GetSafeNormal();
	}
	if (Side.IsNearlyZero())
	{
		Side = FVector::RightVector;
	}
	const FVector Nrm = FVector::CrossProduct(Dir, Side).GetSafeNormal();   // the Hint side
	const int32 Rows = L.Length < 3.0f ? 3 : (L.Length < 7.0f ? 5 : 7);
	const float Phase = Rand(0.0f, 6.28f);
	const int32 Profile = static_cast<int32>(L.Profile);

	TArray<FVector> Mid, Lft, Rgt, Nr;
	TArray<float> Wd;
	Mid.SetNum(Rows + 1);
	Lft.SetNum(Rows + 1);
	Rgt.SetNum(Rows + 1);
	Nr.SetNum(Rows + 1);
	Wd.SetNum(Rows + 1);
	for (int32 i = 0; i <= Rows; ++i)
	{
		const float T = static_cast<float>(i) / Rows;
		Mid[i] = Base + Dir * (L.Length * T) + Nrm * (L.Length * (L.Lift * T - (L.Lift + L.Droop) * T * T) * 0.5f);
		const float W = L.Width * FloraWidth(Profile, T) * (1.0f + L.Ruffle * 0.14f * FMath::Sin(T * 31.0f + Phase));
		const float Wave = L.Ruffle * W * 0.12f * FMath::Sin(T * 23.0f + Phase);
		const float Raise = L.Cup * W * 0.5f;
		Wd[i] = W;
		Lft[i] = Mid[i] - Side * (W * 0.5f) + Nrm * (Raise + Wave);
		Rgt[i] = Mid[i] + Side * (W * 0.5f) + Nrm * (Raise - Wave);
	}
	for (int32 i = 0; i <= Rows; ++i)
	{
		const FVector Tan = (Mid[FMath::Min(i + 1, Rows)] - Mid[FMath::Max(i - 1, 0)]).GetSafeNormal();
		Nr[i] = FVector::CrossProduct(Tan, Side).GetSafeNormal();
		if (Nr[i].IsNearlyZero())
		{
			Nr[i] = Nrm;
		}
	}

	// Blade: top (veined) side and underside, three vertices per row.
	{
		FSection& S = Sec(L.Finish);
		for (int32 Face = 0; Face < 2; ++Face)
		{
			const float Sign = Face == 0 ? 1.0f : -1.0f;
			const FLinearColor Col = Face == 0 ? L.Color : L.Color * 0.82f;   // undersides are paler-dull
			TArray<int32> IL, IM, IR;
			for (int32 i = 0; i <= Rows; ++i)
			{
				IL.Add(Vert(S, Lft[i], Nr[i] * Sign, Col));
				IM.Add(Vert(S, Mid[i], Nr[i] * Sign, Col));
				IR.Add(Vert(S, Rgt[i], Nr[i] * Sign, Col));
			}
			for (int32 i = 0; i < Rows; ++i)
			{
				const FVector F = Nr[i] * Sign;
				QuadIdx(S, IL[i], IM[i], IM[i + 1], IL[i + 1], F);
				QuadIdx(S, IM[i], IR[i], IR[i + 1], IM[i + 1], F);
			}
		}
	}

	if (!L.bVeins || L.Length < 4.5f)
	{
		return;
	}
	// Midrib: a pale strip riding just above the crease, and pairs of side veins sweeping to the margin.
	const float VW = FMath::Max(L.Width * 0.045f, 0.16f);
	const float Lift = 0.05f + L.Width * 0.004f;
	for (int32 i = 0; i < Rows - 1; ++i)
	{
		Strip(Mid[i] + Nr[i] * Lift, Mid[i + 1] + Nr[i + 1] * Lift, Nr[i], VW * (1.0f - 0.5f * i / Rows), L.Vein);
	}
	for (int32 k = 1; k <= L.VeinPairs; ++k)
	{
		const int32 i = FMath::Clamp(FMath::RoundToInt(Rows * (0.12f + 0.68f * k / (L.VeinPairs + 1))), 1, Rows - 1);
		const int32 j = FMath::Min(i + 1, Rows);
		for (int32 SideSign = -1; SideSign <= 1; SideSign += 2)
		{
			const FVector Edge = SideSign < 0 ? Lft[j] : Rgt[j];
			const FVector To = FMath::Lerp(Mid[j], Edge, 0.78f) + Nr[j] * Lift;
			Strip(Mid[i] + Nr[i] * Lift, To, Nr[i], VW * 0.6f, L.Vein);
		}
	}
}

void FMarsFloraBuilder::Tube(const TArray<FVector>& Spine, float R0, float R1, const FLinearColor& Color, int32 Sides)
{
	const int32 N = Spine.Num();
	if (N < 2)
	{
		return;
	}
	FSection& S = Sec(EFinish::Leaf);
	TArray<int32> Rings;
	Rings.Reserve(N * Sides);
	FVector A, B;
	FloraBasis((Spine[1] - Spine[0]).GetSafeNormal(), A, B);
	for (int32 i = 0; i < N; ++i)
	{
		const FVector T = (Spine[FMath::Min(i + 1, N - 1)] - Spine[FMath::Max(i - 1, 0)]).GetSafeNormal();
		A = (A - T * FVector::DotProduct(A, T)).GetSafeNormal();   // parallel transport: no twisting
		if (A.IsNearlyZero())
		{
			FloraBasis(T, A, B);
		}
		B = FVector::CrossProduct(T, A);
		const float R = FMath::Lerp(R0, R1, static_cast<float>(i) / (N - 1));
		for (int32 k = 0; k < Sides; ++k)
		{
			const float Ang = 2.0f * PI * k / Sides;
			const FVector D = A * FMath::Cos(Ang) + B * FMath::Sin(Ang);
			Rings.Add(Vert(S, Spine[i] + D * R, D, Color));
		}
	}
	for (int32 i = 0; i < N - 1; ++i)
	{
		for (int32 k = 0; k < Sides; ++k)
		{
			const int32 K1 = (k + 1) % Sides;
			const int32 V0 = Rings[i * Sides + k];
			const int32 V1 = Rings[i * Sides + K1];
			const int32 V2 = Rings[(i + 1) * Sides + K1];
			const int32 V3 = Rings[(i + 1) * Sides + k];
			QuadIdx(S, V0, V1, V2, V3, S.N[V0] + S.N[V1]);
		}
	}
}

void FMarsFloraBuilder::Blob(const FVector& Center, const FVector& Radii, const FQuat& Rot, const FLinearColor& Color, EFinish Finish, int32 Seg)
{
	FSection& S = Sec(Finish);
	const int32 Slices = FMath::Max(Seg, 4);
	const int32 Stacks = Slices >= 6 ? 4 : 3;
	TArray<int32> Idx;
	for (int32 St = 0; St <= Stacks; ++St)
	{
		const float Th = PI * St / Stacks;
		for (int32 Sl = 0; Sl < Slices; ++Sl)
		{
			const float Ph = 2.0f * PI * Sl / Slices + (St % 2) * PI / Slices;
			const FVector U(FMath::Sin(Th) * FMath::Cos(Ph), FMath::Sin(Th) * FMath::Sin(Ph), FMath::Cos(Th));
			const FVector P = Center + Rot.RotateVector(U * Radii);
			const FVector Nn = Rot.RotateVector(FVector(U.X / Radii.X, U.Y / Radii.Y, U.Z / Radii.Z)).GetSafeNormal();
			Idx.Add(Vert(S, P, Nn, Color));
		}
	}
	for (int32 St = 0; St < Stacks; ++St)
	{
		for (int32 Sl = 0; Sl < Slices; ++Sl)
		{
			const int32 V0 = Idx[St * Slices + Sl];
			const int32 V1 = Idx[St * Slices + (Sl + 1) % Slices];
			const int32 V2 = Idx[(St + 1) * Slices + (Sl + 1) % Slices];
			const int32 V3 = Idx[(St + 1) * Slices + Sl];
			const FVector Out = (S.V[V0] + S.V[V2]) * 0.5f - Center;
			QuadIdx(S, V0, V1, V2, V3, Out);
		}
	}
}

void FMarsFloraBuilder::Disc(const FVector& Center, const FVector& NormalIn, float Radius, const FLinearColor& Color, float Dome, int32 Seg, EFinish Finish)
{
	const FVector N = NormalIn.GetSafeNormal();
	FVector A, B;
	FloraBasis(N, A, B);
	FSection& S = Sec(Finish);
	for (int32 Face = 0; Face < 2; ++Face)
	{
		const FVector Nf = Face == 0 ? N : -N;
		const FLinearColor Col = Face == 0 ? Color : Color * 0.8f;
		const int32 C0 = Vert(S, Center + N * (Dome * Radius), Nf, Col);
		TArray<int32> Rim;
		for (int32 k = 0; k < Seg; ++k)
		{
			const float Ang = 2.0f * PI * k / Seg;
			Rim.Add(Vert(S, Center + (A * FMath::Cos(Ang) + B * FMath::Sin(Ang)) * Radius, Nf, Col));
		}
		for (int32 k = 0; k < Seg; ++k)
		{
			TriIdx(S, C0, Rim[k], Rim[(k + 1) % Seg], Nf);
		}
	}
}

void FMarsFloraBuilder::BoxPart(const FVector& Center, const FVector& Size, const FQuat& Rot, const FLinearColor& Color, EFinish Finish)
{
	FSection& S = Sec(Finish);
	const FVector H = Size * 0.5f;
	for (int32 Axis = 0; Axis < 3; ++Axis)
	{
		for (int32 Sign = -1; Sign <= 1; Sign += 2)
		{
			FVector Nl = FVector::ZeroVector;
			Nl[Axis] = Sign;
			const int32 U = (Axis + 1) % 3;
			const int32 W = (Axis + 2) % 3;
			const FVector Nw = Rot.RotateVector(Nl);
			int32 Corner[4];
			const float Su[4] = { -1, 1, 1, -1 };
			const float Sw[4] = { -1, -1, 1, 1 };
			for (int32 c = 0; c < 4; ++c)
			{
				FVector P = FVector::ZeroVector;
				P[Axis] = Sign * H[Axis];
				P[U] = Su[c] * H[U];
				P[W] = Sw[c] * H[W];
				Corner[c] = Vert(S, Center + Rot.RotateVector(P), Nw, Color);
			}
			QuadIdx(S, Corner[0], Corner[1], Corner[2], Corner[3], Nw);
		}
	}
}

void FMarsFloraBuilder::FlowerHead(const FVector& Center, const FVector& FacingIn, float DiscRadius, const FLinearColor& DiscColor, const TArray<FPetalLayer>& Layers)
{
	const FVector Facing = FacingIn.GetSafeNormal();
	FVector A, B;
	FloraBasis(Facing, A, B);
	for (int32 Li = 0; Li < Layers.Num(); ++Li)
	{
		const FPetalLayer& Ly = Layers[Li];
		const float Offset = (Li % 2) * PI / FMath::Max(Ly.Count, 1) + Rand(-0.1f, 0.1f);
		const float Tilt = FMath::DegreesToRadians(Ly.TiltDeg);
		for (int32 k = 0; k < Ly.Count; ++k)
		{
			const float Ang = Offset + 2.0f * PI * k / Ly.Count + Rand(-0.06f, 0.06f);
			const FVector Out = A * FMath::Cos(Ang) + B * FMath::Sin(Ang);
			const float T = Tilt + FMath::DegreesToRadians(Rand(-6.0f, 6.0f));
			const FVector Dir = Out * FMath::Cos(T) + Facing * FMath::Sin(T);
			FLeafSpec P;
			P.Length = Ly.Length * Rand(0.9f, 1.08f);
			P.Width = Ly.Width;
			P.Profile = Ly.Profile;
			P.Lift = 0.05f;
			P.Droop = Rand(0.02f, 0.18f);
			P.Cup = 0.28f;
			P.Ruffle = Ly.Ruffle;
			P.bVeins = false;
			P.Color = Ly.Color;
			P.Finish = EFinish::Petal;
			Leaf(Center + Out * (DiscRadius * 0.55f) + Facing * (Li * 0.12f), Dir, Facing, P);
		}
	}
	if (DiscRadius > 0.0f)
	{
		Disc(Center + Facing * 0.25f, Facing, DiscRadius, DiscColor, 0.35f, 10, EFinish::Petal);
	}
}

// ----------------------------------------------------------------------------
// Public API
// ----------------------------------------------------------------------------

void FMarsFloraBuilder::AddPlant(EMarsFlora Species, const FVector& Base, float Scale, float YawDeg)
{
	const float Yaw = YawDeg < 0.0f ? Rand(0.0f, 360.0f) : YawDeg;
	const float S = Scale * Rand(0.88f, 1.12f);
	switch (Species)
	{
	case EMarsFlora::Lettuce:     Lettuce(Base, S, Yaw); break;
	case EMarsFlora::Basil:       Basil(Base, S, Yaw); break;
	case EMarsFlora::DwarfTomato: DwarfTomato(Base, S, Yaw); break;
	case EMarsFlora::Zinnia:      Zinnia(Base, S, Yaw); break;
	case EMarsFlora::Marigold:    Marigold(Base, S, Yaw); break;
	case EMarsFlora::Nasturtium:  Nasturtium(Base, S, Yaw); break;
	case EMarsFlora::Sunflower:   Sunflower(Base, S, Yaw); break;
	case EMarsFlora::Fern:        Fern(Base, S, Yaw); break;
	case EMarsFlora::Orchid:      Orchid(Base, S, Yaw); break;
	case EMarsFlora::Wheat:       Wheat(Base, S, Yaw); break;
	}
}

void FMarsFloraBuilder::AddSoil(const FVector& Center, float Radius)
{
	Disc(Center, FloraUp, Radius, FLinearColor(0.16f, 0.1f, 0.065f), 0.05f, 14, EFinish::Soil);
	const int32 Specks = FMath::Clamp(FMath::RoundToInt(Radius * Radius * 0.12f), 6, 40);
	for (int32 i = 0; i < Specks; ++i)
	{
		const float R = Radius * FMath::Sqrt(Rand(0.0f, 0.8f));
		const float A = Rand(0.0f, 2.0f * PI);
		const FVector P = Center + FVector(FMath::Cos(A) * R, FMath::Sin(A) * R, 0.35f);
		if (i % 4 == 3)
		{
			BoxPart(P, FVector(Rand(0.5f, 0.9f), Rand(0.3f, 0.5f), 0.15f), FQuat(FloraUp, Rand(0.0f, PI)), FLinearColor(0.3f, 0.18f, 0.1f));   // bark chip
		}
		else
		{
			Blob(P, FVector(0.22f, 0.22f, 0.16f), FQuat::Identity, FLinearColor(0.9f, 0.9f, 0.86f), EFinish::Soil, 4);             // perlite
		}
	}
}

void FMarsFloraBuilder::AddSoilBed(const FVector& Center, const FVector2D& Size)
{
	const FVector Hx(Size.X * 0.5f, 0.0f, 0.0f);
	const FVector Hy(0.0f, Size.Y * 0.5f, 0.0f);
	FlatQuad(EFinish::Soil, Center - Hx - Hy, Center + Hx - Hy, Center + Hx + Hy, Center - Hx + Hy, FloraUp, FLinearColor(0.16f, 0.1f, 0.065f), false);
	// Gentle mounds and specks so the bed is not a flat brown slab.
	const int32 Mounds = FMath::Clamp(FMath::RoundToInt(Size.X * Size.Y / 900.0f), 2, 18);
	for (int32 i = 0; i < Mounds; ++i)
	{
		const FVector P = Center + FVector(Rand(-0.42f, 0.42f) * Size.X, Rand(-0.38f, 0.38f) * Size.Y, 0.0f);
		Blob(P, FVector(Rand(5.0f, 9.0f), Rand(4.0f, 7.0f), Rand(0.8f, 1.6f)), FQuat(FloraUp, Rand(0.0f, PI)), FLinearColor(0.19f, 0.12f, 0.075f), EFinish::Soil, 6);
	}
	const int32 Specks = FMath::Clamp(FMath::RoundToInt(Size.X * Size.Y / 60.0f), 10, 90);
	for (int32 i = 0; i < Specks; ++i)
	{
		const FVector P = Center + FVector(Rand(-0.47f, 0.47f) * Size.X, Rand(-0.45f, 0.45f) * Size.Y, 0.4f);
		Blob(P, FVector(0.25f, 0.25f, 0.18f), FQuat::Identity, i % 5 == 0 ? FLinearColor(0.32f, 0.19f, 0.1f) : FLinearColor(0.9f, 0.9f, 0.86f), EFinish::Soil, 4);
	}
}

void FMarsFloraBuilder::AddNetCup(const FVector& Base, float S)
{
	// Black net cup rim sitting in the raft, a rockwool plug, a few expanded-clay pebbles.
	Disc(Base + FVector(0, 0, 0.2f), FloraUp, 3.0f * S, FLinearColor(0.05f, 0.05f, 0.055f), 0.0f, 8, EFinish::Soil);
	BoxPart(Base + FVector(0, 0, 0.6f * S), FVector(2.6f, 2.6f, 1.4f) * S, FQuat(FloraUp, Rand(0.0f, 0.6f)), FLinearColor(0.8f, 0.74f, 0.52f));
	for (int32 i = 0; i < 4; ++i)
	{
		const float A = 2.0f * PI * i / 4 + Rand(-0.3f, 0.3f);
		Blob(Base + FVector(FMath::Cos(A) * 2.1f * S, FMath::Sin(A) * 2.1f * S, 0.45f * S), FVector(0.55f, 0.55f, 0.45f) * S, FQuat::Identity,
			FLinearColor(0.55f, 0.3f, 0.16f), EFinish::Soil, 4);
	}
}

EMarsFlora FMarsFloraBuilder::CropForTier(int32 Tier, int32 Index)
{
	switch (Tier)
	{
	case 0:  return Index % 5 == 4 ? EMarsFlora::Wheat : EMarsFlora::Lettuce;
	case 1:  return Index % 3 == 1 ? EMarsFlora::DwarfTomato : EMarsFlora::Basil;
	default:
	{
		static const EMarsFlora Flowers[] = { EMarsFlora::Zinnia, EMarsFlora::Marigold, EMarsFlora::Nasturtium, EMarsFlora::Zinnia, EMarsFlora::Marigold };
		return Flowers[Index % UE_ARRAY_COUNT(Flowers)];
	}
	}
}

int32 FMarsFloraBuilder::GetTriangleCount() const
{
	int32 N = 0;
	for (const FSection& S : Sections)
	{
		N += S.T.Num() / 3;
	}
	return N;
}

UProceduralMeshComponent* FMarsFloraBuilder::Commit()
{
	AActor* Owner = Parent ? Parent->GetOwner() : nullptr;
	if (!Owner || GetTriangleCount() == 0)
	{
		return nullptr;
	}
	// Guard: a single non-finite vertex poisons the component bounds (renderer ensure, broken culling).
	// Pin any such vertex to the section's first finite one so it collapses into a zero-area triangle.
	int32 BadVerts = 0;
	for (FSection& S : Sections)
	{
		const FVector* Anchor = S.V.FindByPredicate([](const FVector& P) { return !P.ContainsNaN(); });
		for (int32 i = 0; i < S.V.Num(); ++i)
		{
			if (S.V[i].ContainsNaN())
			{
				S.V[i] = Anchor ? *Anchor : FVector::ZeroVector;
				++BadVerts;
			}
			if (S.N.IsValidIndex(i) && S.N[i].ContainsNaN())
			{
				S.N[i] = FVector::UpVector;
			}
		}
	}
	if (BadVerts > 0)
	{
		UE_LOG(LogMarsSurvival, Warning, TEXT("Flora on %s: %d non-finite vertices pinned"), *Owner->GetName(), BadVerts);
	}
	// Runtime-only (transient): plants are regrown every play session and never bloat the saved map.
	UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(Owner, NAME_None, RF_Transient);
	Mesh->SetupAttachment(Parent);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCollisionProfileName(TEXT("NoCollision"));
	Mesh->SetCastShadow(false);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->ComponentTags.Add(TEXT("NoDetail"));
	Mesh->ComponentTags.Add(TEXT("Flora"));
	Mesh->RegisterComponent();

	static const TArray<FVector2D> NoUV;
	static const TArray<FProcMeshTangent> NoTangents;
	UMaterialInterface* Base = AMarsPropBuilder::GetSurfaceMaterial();
	int32 SectionIndex = 0;
	for (int32 f = 0; f < static_cast<int32>(EFinish::Count); ++f)
	{
		FSection& S = Sections[f];
		if (S.T.Num() == 0)
		{
			continue;
		}
		Mesh->CreateMeshSection_LinearColor(SectionIndex, S.V, S.T, S.N, NoUV, S.C, NoTangents, false);
		if (Base)
		{
			UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Base, Mesh);
			MID->SetVectorParameterValue(TEXT("BaseColor"), FLinearColor::White);
			MID->SetVectorParameterValue(TEXT("EmissiveColor"), FLinearColor::Black);
			MID->SetScalarParameterValue(TEXT("UseVertexColor"), 1.0f);
			MID->SetScalarParameterValue(TEXT("PatternType"), 0.0f);
			MID->SetScalarParameterValue(TEXT("JitterAmount"), 0.0015f);
			MID->SetScalarParameterValue(TEXT("Roughness"), FloraFinishes[f].Roughness);
			MID->SetScalarParameterValue(TEXT("Specular"), FloraFinishes[f].Specular);
			MID->SetScalarParameterValue(TEXT("Metallic"), 0.0f);
			Mesh->SetMaterial(SectionIndex, MID);
		}
		++SectionIndex;
		S = FSection();
	}
	return Mesh;
}

// ----------------------------------------------------------------------------
// Species
// ----------------------------------------------------------------------------

void FMarsFloraBuilder::Lettuce(const FVector& B, float S, float Yaw)
{
	// Butterhead rosette: wide, ruffled, cupped leaves in three rings, darker and flatter outside.
	const bool bRed = Rng.FRand() < 0.25f;
	const FLinearColor Outer = bRed ? FLinearColor(0.36f, 0.13f, 0.11f) : FLinearColor(0.27f, 0.57f, 0.15f);
	const FLinearColor Middle = bRed ? FLinearColor(0.44f, 0.3f, 0.14f) : FLinearColor(0.42f, 0.7f, 0.22f);
	const FLinearColor Inner(0.66f, 0.84f, 0.34f);
	struct FRing { int32 Count; float Len; float Wid; float Tilt; float Droop; float Cup; FLinearColor Col; };
	const FRing Rings[3] =
	{
		{ 7, 10.5f, 8.5f, 68.0f, 0.9f, 0.35f, Outer },
		{ 6, 8.0f, 6.8f, 46.0f, 0.55f, 0.45f, Middle },
		{ 5, 5.5f, 5.0f, 20.0f, 0.2f, 0.6f, Inner },
	};
	for (int32 r = 0; r < 3; ++r)
	{
		const FRing& R = Rings[r];
		for (int32 k = 0; k < R.Count; ++k)
		{
			const float LeafYaw = Yaw + 360.0f * k / R.Count + r * 25.0f + Rand(-8.0f, 8.0f);
			const FVector H = FloraHoriz(LeafYaw);
			FLeafSpec L;
			L.Length = R.Len * S * Rand(0.9f, 1.1f);
			L.Width = R.Wid * S;
			L.Lift = 0.3f;
			L.Droop = R.Droop;
			L.Cup = R.Cup;
			L.Ruffle = 0.9f;
			L.VeinPairs = 3;
			L.Color = R.Col;
			L.Vein = FLinearColor(0.82f, 0.92f, 0.66f);
			Leaf(B + H * (0.6f * S * (2 - r)) + FloraUp * (0.5f * S * r), FloraTilt(H, R.Tilt + Rand(-6.0f, 6.0f)), FloraUp, L);
		}
	}
}

void FMarsFloraBuilder::Basil(const FVector& B, float S, float Yaw)
{
	const FLinearColor StemCol(0.3f, 0.5f, 0.18f);
	const FLinearColor LeafCol(0.1f, 0.4f, 0.09f);
	const float Height = 14.0f * S * Rand(0.85f, 1.1f);
	const FVector Lean = FloraHoriz(Yaw) * Rand(0.0f, 2.0f) * S;
	TArray<FVector> Spine;
	for (int32 i = 0; i <= 4; ++i)
	{
		const float F = i / 4.0f;
		Spine.Add(B + FloraUp * (Height * F) + Lean * F * F);
	}
	Tube(Spine, 0.45f * S, 0.25f * S, StemCol, 4);
	// Bushy: side shoots from the lowest node, each with its own small pair of leaves.
	for (int32 Shoot = 0; Shoot < 2; ++Shoot)
	{
		const FVector From = FloraAlong(Spine, 0.25f);
		const FVector Dir = FloraTilt(FloraHoriz(Yaw + 45.0f + Shoot * 180.0f), 45.0f);
		const FVector To = From + Dir * 6.0f * S;
		Tube({ From, To }, 0.25f * S, 0.18f * S, StemCol, 3);
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			FLeafSpec L;
			L.Length = 4.2f * S;
			L.Width = 2.8f * S;
			L.Cup = 0.45f;
			L.Droop = 0.4f;
			L.VeinPairs = 2;
			L.Color = LeafCol;
			L.Vein = FLinearColor(0.3f, 0.6f, 0.25f);
			L.Finish = EFinish::Glossy;
			Leaf(To, FloraTilt(FloraHoriz(Yaw + 45.0f + Shoot * 180.0f + Side * 60.0f), 55.0f), FloraUp, L);
		}
	}
	// Decussate leaf pairs: each node turns 90 degrees.
	for (int32 n = 0; n < 4; ++n)
	{
		const FVector At = FloraAlong(Spine, 0.2f + 0.2f * n);
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const FVector H = FloraHoriz(Yaw + n * 90.0f + Side * 180.0f);
			FLeafSpec L;
			L.Length = (7.0f - n * 0.9f) * S;
			L.Width = 4.4f * S * (1.0f - n * 0.1f);
			L.Lift = 0.25f;
			L.Droop = 0.55f;
			L.Cup = 0.45f;
			L.VeinPairs = 3;
			L.Color = LeafCol;
			L.Vein = FLinearColor(0.3f, 0.6f, 0.25f);
			L.Finish = EFinish::Glossy;
			Leaf(At, FloraTilt(H, 62.0f), FloraUp, L);
		}
	}
	const FVector Top = Spine.Last();
	for (int32 k = 0; k < 4; ++k)
	{
		FLeafSpec L;
		L.Length = 2.8f * S;
		L.Width = 1.8f * S;
		L.Cup = 0.5f;
		L.Droop = 0.2f;
		L.bVeins = false;
		L.Color = FLinearColor(0.18f, 0.5f, 0.12f);
		L.Finish = EFinish::Glossy;
		Leaf(Top, FloraTilt(FloraHoriz(Yaw + 45.0f + k * 90.0f), 28.0f), FloraUp, L);
	}
	if (Rng.FRand() < 0.3f)
	{
		// Going to flower: a short spike of white florets.
		for (int32 f = 0; f < 6; ++f)
		{
			Blob(Top + FloraUp * (1.0f + f * 0.9f) * S + FloraHoriz(f * 120.0f) * 0.4f * S, FVector(0.35f, 0.35f, 0.3f) * S, FQuat::Identity, FLinearColor(0.95f, 0.93f, 0.95f), EFinish::Petal, 4);
		}
	}
}

void FMarsFloraBuilder::DwarfTomato(const FVector& B, float S, float Yaw)
{
	const FLinearColor StemCol(0.28f, 0.45f, 0.16f);
	const FLinearColor LeafCol(0.15f, 0.36f, 0.11f);
	const float Height = 26.0f * S * Rand(0.85f, 1.05f);
	TArray<FVector> Spine;
	for (int32 i = 0; i <= 4; ++i)
	{
		const float F = i / 4.0f;
		Spine.Add(B + FloraUp * (Height * F) + FloraHoriz(Yaw + i * 70.0f) * ((i % 2 == 0 ? -1.0f : 1.0f) * 1.1f * S * F));
	}
	Tube(Spine, 0.75f * S, 0.35f * S, StemCol, 5);
	for (int32 n = 0; n < 4; ++n)
	{
		const float NodeYaw = Yaw + n * 137.5f;
		const FVector Node = FloraAlong(Spine, 0.22f + 0.2f * n);
		const FVector Dir = FloraTilt(FloraHoriz(NodeYaw), 58.0f);
		const float Len = 11.0f * S * (1.0f - 0.12f * n);
		// Compound leaf: a rachis with three pairs of serrated leaflets and a terminal one.
		TArray<FVector> Rachis;
		for (int32 r = 0; r <= 3; ++r)
		{
			const float T = r / 3.0f;
			Rachis.Add(Node + Dir * (Len * T) - FloraUp * (2.0f * S * T * T));
		}
		Tube(Rachis, 0.22f * S, 0.12f * S, StemCol, 3);
		const FVector Across = FVector::CrossProduct(FloraUp, Dir).GetSafeNormal();
		for (int32 p = 0; p < 3; ++p)
		{
			const FVector At = FloraAlong(Rachis, 0.35f + 0.25f * p);
			for (int32 Side = -1; Side <= 1; Side += 2)
			{
				FLeafSpec L;
				L.Length = 5.0f * S;
				L.Width = 2.8f * S;
				L.Ruffle = 0.6f;
				L.Droop = 0.5f;
				L.Cup = 0.15f;
				L.VeinPairs = 2;
				L.Color = LeafCol;
				L.Vein = FLinearColor(0.35f, 0.55f, 0.25f);
				Leaf(At, (Across * (0.8f * Side) + Dir * 0.5f + FloraUp * 0.1f).GetSafeNormal(), FloraUp, L);
			}
		}
		FLeafSpec Tip;
		Tip.Length = 4.5f * S;
		Tip.Width = 2.4f * S;
		Tip.Ruffle = 0.6f;
		Tip.Droop = 0.6f;
		Tip.Color = LeafCol;
		Tip.Vein = FLinearColor(0.35f, 0.55f, 0.25f);
		Leaf(Rachis.Last(), Dir, FloraUp, Tip);

		if (n == 1 || n == 2)
		{
			// A truss of fruit hanging off the node, ripening unevenly.
			const FVector TrussDir = FloraTilt(FloraHoriz(NodeYaw + 50.0f), 105.0f);
			const FVector End = Node + TrussDir * 5.0f * S;
			Tube({ Node, Node + TrussDir * 2.5f * S, End }, 0.2f * S, 0.15f * S, StemCol, 3);
			const int32 Fruits = Rng.RandRange(3, 4);
			for (int32 f = 0; f < Fruits; ++f)
			{
				const FVector At = End + FloraHoriz(NodeYaw + f * 95.0f) * 2.0f * S - FloraUp * (1.5f + f * 0.6f) * S;
				const float R = Rand(1.5f, 2.0f) * S;
				const float Ripe = Rng.FRand();
				const FLinearColor Col = Ripe < 0.35f ? FLinearColor(0.45f, 0.65f, 0.15f) : (Ripe < 0.6f ? FLinearColor(0.95f, 0.45f, 0.08f) : FLinearColor(0.85f, 0.11f, 0.06f));
				Blob(At, FVector(R, R, R * 0.88f), FQuat::Identity, Col, EFinish::Fruit, 8);
				for (int32 Sp = 0; Sp < 5; ++Sp)
				{
					FLeafSpec Sepal;
					Sepal.Length = 1.2f * S;
					Sepal.Width = 0.35f * S;
					Sepal.Profile = EProfile::Lance;
					Sepal.bVeins = false;
					Sepal.Droop = 0.6f;
					Sepal.Color = FLinearColor(0.2f, 0.45f, 0.14f);
					Leaf(At + FloraUp * R * 0.85f, FloraTilt(FloraHoriz(Sp * 72.0f), 70.0f), FloraUp, Sepal);
				}
			}
		}
	}
	// Yellow star flowers near the top.
	const FVector Top = Spine.Last();
	for (int32 f = 0; f < 2; ++f)
	{
		const FVector Fc = Top + FloraHoriz(Yaw + 90.0f + f * 160.0f) * 2.5f * S - FloraUp * 1.0f * S;
		const FVector Facing = (FloraHoriz(Yaw + 90.0f + f * 160.0f) - FloraUp * 0.4f).GetSafeNormal();
		TArray<FPetalLayer> Layers;
		FPetalLayer Star;
		Star.Count = 5;
		Star.Length = 1.3f * S;
		Star.Width = 0.5f * S;
		Star.TiltDeg = -30.0f;
		Star.Color = FLinearColor(0.98f, 0.86f, 0.15f);
		Star.Profile = EProfile::Lance;
		Layers.Add(Star);
		FlowerHead(Fc, Facing, 0.0f, FLinearColor::Black, Layers);
		Blob(Fc + Facing * 0.4f * S, FVector(0.3f, 0.3f, 0.55f) * S, FRotationMatrix::MakeFromZ(Facing).ToQuat(), FLinearColor(0.85f, 0.85f, 0.2f), EFinish::Petal, 4);
	}
}

void FMarsFloraBuilder::Zinnia(const FVector& B, float S, float Yaw)
{
	static const FLinearColor Palettes[][2] =
	{
		{ FLinearColor(0.86f, 0.1f, 0.45f), FLinearColor(0.7f, 0.06f, 0.35f) },    // magenta
		{ FLinearColor(0.98f, 0.42f, 0.26f), FLinearColor(0.92f, 0.3f, 0.18f) },   // coral
		{ FLinearColor(0.98f, 0.8f, 0.16f), FLinearColor(0.95f, 0.64f, 0.1f) },    // yellow
		{ FLinearColor(0.98f, 0.62f, 0.75f), FLinearColor(0.92f, 0.45f, 0.62f) },  // pink
		{ FLinearColor(0.98f, 0.55f, 0.1f), FLinearColor(0.92f, 0.4f, 0.06f) },    // orange
	};
	const int32 Pal = Rng.RandRange(0, static_cast<int32>(UE_ARRAY_COUNT(Palettes)) - 1);
	const FLinearColor ColA = Palettes[Pal][0];
	const FLinearColor ColB = Palettes[Pal][1];
	const FLinearColor StemCol(0.24f, 0.46f, 0.16f);
	const float Height = 20.0f * S * Rand(0.85f, 1.1f);
	const FVector Bend = FloraHoriz(Yaw) * Rand(0.5f, 2.5f) * S;
	TArray<FVector> Spine;
	for (int32 i = 0; i <= 4; ++i)
	{
		const float F = i / 4.0f;
		Spine.Add(B + FloraUp * (Height * F) + Bend * F * F);
	}
	Tube(Spine, 0.45f * S, 0.32f * S, StemCol, 4);
	// A basal rosette so the plant has a body, not just a stalk.
	for (int32 k = 0; k < 5; ++k)
	{
		FLeafSpec L;
		L.Length = 7.5f * S * Rand(0.85f, 1.1f);
		L.Width = 2.9f * S;
		L.Profile = EProfile::Lance;
		L.Droop = 0.6f;
		L.Lift = 0.35f;
		L.Cup = 0.25f;
		L.VeinPairs = 2;
		L.Color = FLinearColor(0.18f, 0.42f, 0.12f);
		L.Vein = FLinearColor(0.45f, 0.62f, 0.3f);
		Leaf(B + FloraUp * 0.5f * S, FloraTilt(FloraHoriz(Yaw + 72.0f * k + Rand(-12.0f, 12.0f)), 66.0f), FloraUp, L);
	}
	for (int32 n = 0; n < 3; ++n)
	{
		const FVector At = FloraAlong(Spine, 0.2f + 0.2f * n);
		for (int32 Side = 0; Side < 2; ++Side)
		{
			FLeafSpec L;
			L.Length = 7.0f * S * (1.0f - 0.15f * n);
			L.Width = 2.4f * S;
			L.Profile = EProfile::Lance;
			L.Droop = 0.38f;
			L.Lift = 0.25f;
			L.Cup = 0.25f;
			L.VeinPairs = 2;
			L.Color = FLinearColor(0.2f, 0.44f, 0.13f);
			L.Vein = FLinearColor(0.45f, 0.62f, 0.3f);
			Leaf(At, FloraTilt(FloraHoriz(Yaw + 90.0f * n + 180.0f * Side), 60.0f), FloraUp, L);
		}
	}
	const FVector Facing = FloraTilt(FloraHoriz(Yaw + Rand(-30.0f, 30.0f)), Rand(10.0f, 28.0f));
	const FVector Head = Spine.Last();
	TArray<FPetalLayer> Layers;
	const struct { int32 Count; float Len; float Wid; float Tilt; bool bA; float Ruffle; } Rows[4] =
	{
		{ 14, 4.4f, 1.9f, 4.0f, true, 0.2f },
		{ 12, 3.5f, 1.7f, 22.0f, true, 0.25f },
		{ 10, 2.5f, 1.35f, 48.0f, false, 0.3f },
		{ 8, 1.5f, 1.0f, 70.0f, false, 0.3f },
	};
	for (const auto& R : Rows)
	{
		FPetalLayer Ly;
		Ly.Count = R.Count;
		Ly.Length = R.Len * S;
		Ly.Width = R.Wid * S;
		Ly.TiltDeg = R.Tilt;
		Ly.Color = R.bA ? ColA : ColB;
		Ly.Ruffle = R.Ruffle;
		Layers.Add(Ly);
	}
	FlowerHead(Head, Facing, 1.2f * S, FLinearColor(0.42f, 0.26f, 0.06f), Layers);
	FVector A, Bv;
	FloraBasis(Facing, A, Bv);
	for (int32 k = 0; k < 9; ++k)
	{
		const float Ang = 2.0f * PI * k / 9;
		Blob(Head + Facing * 0.7f * S + (A * FMath::Cos(Ang) + Bv * FMath::Sin(Ang)) * 0.95f * S, FVector(0.28f, 0.28f, 0.4f) * S,
			FRotationMatrix::MakeFromZ(Facing).ToQuat(), FLinearColor(0.98f, 0.82f, 0.12f), EFinish::Petal, 4);   // disc florets
	}
	if (Rng.FRand() < 0.45f)
	{
		// A side bud, colour just showing at the tip.
		const FVector From = FloraAlong(Spine, 0.62f);
		const FVector Dir = FloraTilt(FloraHoriz(Yaw + 150.0f), 35.0f);
		const FVector Bud = From + Dir * 6.0f * S;
		Tube({ From, From + Dir * 3.0f * S, Bud }, 0.25f * S, 0.2f * S, StemCol, 3);
		Blob(Bud, FVector(0.9f, 0.9f, 1.3f) * S, FRotationMatrix::MakeFromZ(Dir).ToQuat(), FLinearColor(0.25f, 0.48f, 0.16f), EFinish::Leaf, 6);
		Blob(Bud + Dir * 1.0f * S, FVector(0.5f, 0.5f, 0.6f) * S, FRotationMatrix::MakeFromZ(Dir).ToQuat(), ColA, EFinish::Petal, 4);
	}
}

void FMarsFloraBuilder::Marigold(const FVector& B, float S, float Yaw)
{
	const FLinearColor StemCol(0.22f, 0.4f, 0.14f);
	const FLinearColor LeafCol(0.12f, 0.32f, 0.1f);
	const FLinearColor Orange(0.98f, 0.48f, 0.05f);
	const FLinearColor Gold(0.98f, 0.68f, 0.08f);
	const FLinearColor Deep(0.92f, 0.36f, 0.04f);
	for (int32 st = 0; st < 4; ++st)
	{
		const float StemYaw = Yaw + st * 90.0f + Rand(-20.0f, 20.0f);
		const FVector Dir = FloraTilt(FloraHoriz(StemYaw), Rand(10.0f, 26.0f));
		const float Height = Rand(12.0f, 17.0f) * S;
		TArray<FVector> Spine;
		for (int32 i = 0; i <= 3; ++i)
		{
			Spine.Add(B + Dir * (Height * i / 3.0f));
		}
		Tube(Spine, 0.34f * S, 0.24f * S, StemCol, 4);
		// Feathery pinnate leaves: a fine rachis lined with tiny leaflets, dense like a real bush.
		for (int32 n = 0; n < 5; ++n)
		{
			const FVector At = FloraAlong(Spine, 0.12f + 0.16f * n);
			const FVector RDir = FloraTilt(FloraHoriz(StemYaw + (n % 2 == 0 ? 80.0f : -80.0f) + Rand(-15.0f, 15.0f)), 70.0f);
			const FVector REnd = At + RDir * 5.5f * S;
			Tube({ At, REnd }, 0.1f * S, 0.06f * S, StemCol, 3);
			const FVector Across = FVector::CrossProduct(FloraUp, RDir).GetSafeNormal();
			for (int32 p = 0; p < 6; ++p)
			{
				const FVector Lp = FMath::Lerp(At, REnd, (p + 1) / 7.0f);
				for (int32 Side = -1; Side <= 1; Side += 2)
				{
					FLeafSpec L;
					L.Length = 2.0f * S * (1.0f - p * 0.08f);
					L.Width = 0.6f * S;
					L.Profile = EProfile::Lance;
					L.bVeins = false;
					L.Droop = 0.2f;
					L.Color = LeafCol;
					Leaf(Lp, (Across * (0.8f * Side) + RDir * 0.6f).GetSafeNormal(), FloraUp, L);
				}
			}
		}
		// The pom-pom: layers of frilled petals closing into a dome.
		const FVector Facing = FloraTilt(FloraHoriz(StemYaw), Rand(5.0f, 20.0f));
		TArray<FPetalLayer> Layers;
		const struct { int32 Count; float Len; float Wid; float Tilt; FLinearColor Col; } Rows[4] =
		{
			{ 12, 2.7f, 1.9f, 8.0f, Orange },
			{ 10, 2.3f, 1.7f, 35.0f, Gold },
			{ 8, 1.8f, 1.4f, 60.0f, Deep },
			{ 6, 1.2f, 1.0f, 80.0f, Gold },
		};
		for (const auto& R : Rows)
		{
			FPetalLayer Ly;
			Ly.Count = R.Count;
			Ly.Length = R.Len * S;
			Ly.Width = R.Wid * S;
			Ly.TiltDeg = R.Tilt;
			Ly.Color = R.Col;
			Ly.Ruffle = 1.0f;
			Layers.Add(Ly);
		}
		FlowerHead(Spine.Last(), Facing, 0.6f * S, FLinearColor(0.85f, 0.4f, 0.04f), Layers);
	}
}

void FMarsFloraBuilder::Nasturtium(const FVector& B, float S, float Yaw)
{
	const FLinearColor StalkCol(0.42f, 0.62f, 0.28f);
	const FLinearColor LeafCol(0.36f, 0.62f, 0.26f);
	const FLinearColor VeinCol(0.66f, 0.84f, 0.52f);
	// Round shield leaves on long, curving stalks, veins radiating from the centre.
	for (int32 k = 0; k < 10; ++k)
	{
		const float LeafYaw = Yaw + k * 36.0f + Rand(-12.0f, 12.0f);
		const FVector H = FloraHoriz(LeafYaw);
		const float Len = Rand(6.0f, 13.0f) * S;
		TArray<FVector> Stalk;
		for (int32 i = 0; i <= 3; ++i)
		{
			const float T = i / 3.0f;
			Stalk.Add(B + H * (Len * 0.7f * T) + FloraUp * (Len * (0.9f * T - 0.3f * T * T)));
		}
		Tube(Stalk, 0.18f * S, 0.14f * S, StalkCol, 3);
		const FVector N = FloraTilt(H, Rand(15.0f, 35.0f));
		const float R = Rand(2.4f, 3.6f) * S;
		const FVector C = Stalk.Last();
		Disc(C, N, R, LeafCol, 0.06f, 12);
		FVector A, Bv;
		FloraBasis(N, A, Bv);
		for (int32 v = 0; v < 8; ++v)
		{
			const float Ang = 2.0f * PI * v / 8;
			Strip(C + N * 0.12f, C + (A * FMath::Cos(Ang) + Bv * FMath::Sin(Ang)) * R * 0.9f + N * 0.06f, N, 0.12f * S, VeinCol);
		}
	}
	// Trumpet flowers: five rounded petals, a darker throat, a spur pointing back.
	static const FLinearColor Colors[] = { FLinearColor(0.96f, 0.36f, 0.04f), FLinearColor(0.9f, 0.14f, 0.05f), FLinearColor(0.98f, 0.7f, 0.1f) };
	for (int32 f = 0; f < 3; ++f)
	{
		const FVector H = FloraHoriz(Yaw + 30.0f + f * 120.0f + Rand(-20.0f, 20.0f));
		const float Len = Rand(8.0f, 11.0f) * S;
		TArray<FVector> Stalk;
		for (int32 i = 0; i <= 3; ++i)
		{
			const float T = i / 3.0f;
			Stalk.Add(B + H * (Len * 0.8f * T) + FloraUp * (Len * (1.0f * T - 0.35f * T * T)));
		}
		Tube(Stalk, 0.14f * S, 0.12f * S, StalkCol, 3);
		const FVector Facing = (H * 0.8f + FloraUp * 0.6f).GetSafeNormal();
		const FVector Fc = Stalk.Last();
		const FLinearColor Col = Colors[f % UE_ARRAY_COUNT(Colors)];
		TArray<FPetalLayer> Layers;
		FPetalLayer Ly;
		Ly.Count = 5;
		Ly.Length = 2.2f * S;
		Ly.Width = 2.1f * S;
		Ly.TiltDeg = 15.0f;
		Ly.Color = Col;
		Layers.Add(Ly);
		FlowerHead(Fc, Facing, 0.45f * S, Col * 0.55f, Layers);
		const FVector SpurEnd = Fc - Facing * 2.4f * S + FloraUp * 0.6f * S;
		Tube({ Fc, FMath::Lerp(Fc, SpurEnd, 0.5f), SpurEnd }, 0.35f * S, 0.08f * S, Col * 0.9f, 4);
	}
}

void FMarsFloraBuilder::Sunflower(const FVector& B, float S, float Yaw)
{
	const FLinearColor StemCol(0.32f, 0.48f, 0.18f);
	const FLinearColor LeafCol(0.2f, 0.45f, 0.12f);
	const float Height = 42.0f * S * Rand(0.9f, 1.08f);
	const FVector Facing = (FloraHoriz(Yaw) * 0.75f + FloraUp * 0.65f).GetSafeNormal();
	TArray<FVector> Spine;
	for (int32 i = 0; i <= 5; ++i)
	{
		const float F = i / 5.0f;
		Spine.Add(B + FloraUp * (Height * F) + FloraHoriz(Yaw) * (2.5f * S * F * F));
	}
	Tube(Spine, 1.3f * S, 0.8f * S, StemCol, 6);
	for (int32 n = 0; n < 5; ++n)
	{
		const FVector At = FloraAlong(Spine, 0.18f + 0.13f * n);
		const FVector H = FloraHoriz(Yaw + 90.0f + n * 144.0f);
		const FVector PetEnd = At + FloraTilt(H, 55.0f) * 2.5f * S;
		Tube({ At, PetEnd }, 0.35f * S, 0.25f * S, StemCol, 4);
		FLeafSpec L;
		L.Length = 11.0f * S * (1.0f - 0.08f * n);
		L.Width = 9.0f * S * (1.0f - 0.08f * n);
		L.Profile = EProfile::Heart;
		L.Droop = 0.7f;
		L.Lift = 0.2f;
		L.Cup = 0.2f;
		L.Ruffle = 0.3f;
		L.VeinPairs = 4;
		L.Color = LeafCol;
		L.Vein = FLinearColor(0.45f, 0.62f, 0.3f);
		Leaf(PetEnd, FloraTilt(H, 75.0f), FloraUp, L);
	}
	const FVector Head = Spine.Last() + Facing * 1.0f * S;
	// Green sepals behind the head, two rings of ray petals, then the seed disc.
	TArray<FPetalLayer> Back;
	FPetalLayer Sepals;
	Sepals.Count = 16;
	Sepals.Length = 2.4f * S;
	Sepals.Width = 0.9f * S;
	Sepals.TiltDeg = -20.0f;
	Sepals.Color = FLinearColor(0.22f, 0.42f, 0.13f);
	Sepals.Profile = EProfile::Lance;
	Back.Add(Sepals);
	FlowerHead(Head - Facing * 0.6f * S, Facing, 3.6f * S, FLinearColor::Black, Back);
	TArray<FPetalLayer> Rays;
	FPetalLayer R1;
	R1.Count = 20;
	R1.Length = 6.0f * S;
	R1.Width = 2.0f * S;
	R1.TiltDeg = 6.0f;
	R1.Color = FLinearColor(0.98f, 0.78f, 0.08f);
	R1.Ruffle = 0.15f;
	R1.Profile = EProfile::Lance;
	Rays.Add(R1);
	FPetalLayer R2 = R1;
	R2.Count = 18;
	R2.Length = 5.0f * S;
	R2.Width = 1.8f * S;
	R2.TiltDeg = 18.0f;
	R2.Color = FLinearColor(0.96f, 0.66f, 0.06f);
	Rays.Add(R2);
	FlowerHead(Head, Facing, 4.6f * S, FLinearColor(0.22f, 0.12f, 0.04f), Rays);
	// Seed spiral (golden angle).
	FVector A, Bv;
	FloraBasis(Facing, A, Bv);
	for (int32 k = 0; k < 48; ++k)
	{
		const float R = 4.2f * S * FMath::Sqrt((k + 0.5f) / 48.0f);
		const float Ang = k * 2.39996f;
		Blob(Head + Facing * (0.25f + 1.3f * S * (1.0f - R / (4.6f * S))) + (A * FMath::Cos(Ang) + Bv * FMath::Sin(Ang)) * R, FVector(0.32f, 0.32f, 0.22f) * S,
			FRotationMatrix::MakeFromZ(Facing).ToQuat(), k % 2 == 0 ? FLinearColor(0.12f, 0.07f, 0.03f) : FLinearColor(0.35f, 0.22f, 0.08f), EFinish::Petal, 4);
	}
}

void FMarsFloraBuilder::Fern(const FVector& B, float S, float Yaw)
{
	const FLinearColor RachisCol(0.3f, 0.42f, 0.16f);
	const FLinearColor ColA(0.2f, 0.5f, 0.15f);
	const FLinearColor ColB(0.3f, 0.6f, 0.2f);
	for (int32 k = 0; k < 9; ++k)
	{
		const FVector H = FloraHoriz(Yaw + k * 40.0f + Rand(-10.0f, 10.0f));
		const float L = 26.0f * S * Rand(0.8f, 1.15f);
		TArray<FVector> Spine;
		for (int32 i = 0; i <= 8; ++i)
		{
			const float T = i / 8.0f;
			Spine.Add(B + H * (L * 0.75f * T) + FloraUp * (L * (1.1f * T - 0.95f * T * T)));
		}
		Tube(Spine, 0.25f * S, 0.08f * S, RachisCol, 3);
		const FLinearColor Col = k % 2 == 0 ? ColA : ColB;
		for (int32 j = 0; j < 13; ++j)
		{
			const float T = 0.12f + 0.86f * j / 13.0f;
			const FVector P = FloraAlong(Spine, T);
			const FVector Tan = FloraTangent(Spine, T);
			FVector Side = FVector::CrossProduct(Tan, FloraUp).GetSafeNormal();
			if (Side.IsNearlyZero())
			{
				Side = FVector::CrossProduct(Tan, H).GetSafeNormal();
			}
			for (int32 Sg = -1; Sg <= 1; Sg += 2)
			{
				FLeafSpec Lf;
				Lf.Length = 4.6f * S * (1.0f - 0.7f * T);
				Lf.Width = 1.0f * S * (1.0f - 0.5f * T);
				Lf.Profile = EProfile::Lance;
				Lf.bVeins = false;
				Lf.Droop = 0.25f;
				Lf.Lift = 0.1f;
				Lf.Cup = 0.2f;
				Lf.Color = Col;
				Leaf(P, (Side * (0.85f * Sg) + Tan * 0.5f).GetSafeNormal(), FloraUp, Lf);
			}
		}
		FLeafSpec TipLf;
		TipLf.Length = 1.6f * S;
		TipLf.Width = 0.6f * S;
		TipLf.Profile = EProfile::Lance;
		TipLf.bVeins = false;
		TipLf.Color = Col;
		Leaf(Spine.Last(), FloraTangent(Spine, 1.0f), FloraUp, TipLf);
	}
}

void FMarsFloraBuilder::Orchid(const FVector& B, float S, float Yaw)
{
	const bool bPink = Rng.FRand() < 0.5f;
	const FLinearColor PetalCol = bPink ? FLinearColor(0.95f, 0.62f, 0.82f) : FLinearColor(0.95f, 0.94f, 0.96f);
	const FLinearColor LipCol = Rng.FRand() < 0.7f ? FLinearColor(0.78f, 0.14f, 0.42f) : FLinearColor(0.95f, 0.8f, 0.25f);
	const FLinearColor LeafCol(0.08f, 0.28f, 0.1f);
	// Broad, glossy, strap-like leaves in an alternating fan.
	for (int32 k = 0; k < 4; ++k)
	{
		const FVector H = FloraHoriz(Yaw + 90.0f + (k % 2) * 180.0f + Rand(-20.0f, 20.0f) + k * 12.0f);
		FLeafSpec L;
		L.Length = 15.0f * S * (1.0f - 0.08f * k);
		L.Width = 6.0f * S;
		L.Lift = 0.35f;
		L.Droop = 0.55f;
		L.Cup = 0.25f;
		L.VeinPairs = 2;
		L.Color = LeafCol;
		L.Vein = FLinearColor(0.2f, 0.42f, 0.18f);
		L.Finish = EFinish::Glossy;
		Leaf(B + FloraUp * (0.6f * k) * S, FloraTilt(H, 72.0f), FloraUp, L);
	}
	// Silvery aerial roots over the rim.
	for (int32 r = 0; r < 2; ++r)
	{
		const FVector H = FloraHoriz(Yaw + 40.0f + r * 150.0f);
		Tube({ B + FloraUp * 0.5f * S, B + H * 4.0f * S + FloraUp * 1.5f * S, B + H * 7.0f * S - FloraUp * 1.0f * S, B + H * 8.0f * S - FloraUp * 4.0f * S },
			0.35f * S, 0.25f * S, FLinearColor(0.55f, 0.6f, 0.48f), 4);
	}
	// The flower spike: straight up, then arching forward with blooms along the arch.
	const FVector H = FloraHoriz(Yaw);
	TArray<FVector> Spike;
	for (int32 i = 0; i <= 8; ++i)
	{
		const float T = i / 8.0f;
		if (T < 0.6f)
		{
			Spike.Add(B + FloraUp * (32.0f * S * T / 0.6f) + H * (1.0f * S * T));
		}
		else
		{
			const float U = (T - 0.6f) / 0.4f;
			Spike.Add(B + FloraUp * (32.0f * S + 4.0f * S * FMath::Sin(U * PI * 0.5f) - 7.0f * S * U * U) + H * (0.6f * S + 14.0f * S * U));
		}
	}
	Tube(Spike, 0.25f * S, 0.18f * S, FLinearColor(0.35f, 0.42f, 0.25f), 4);
	for (int32 b = 0; b < 5; ++b)
	{
		const float T = 0.62f + 0.075f * b;
		const FVector At = FloraAlong(Spike, T) - FloraUp * 1.2f * S;
		const FVector Facing = (H * 0.9f + FloraUp * 0.15f + FVector::CrossProduct(FloraUp, H) * Rand(-0.25f, 0.25f)).GetSafeNormal();
		FVector A, Bv;
		FloraBasis(Facing, A, Bv);
		// Make "up" in the flower's plane point to the sky so the lip hangs at the bottom.
		const FVector FUp = (FloraUp - Facing * FVector::DotProduct(FloraUp, Facing)).GetSafeNormal();
		const FVector FRight = FVector::CrossProduct(Facing, FUp).GetSafeNormal();
		auto Around = [&](float Deg) { const float R = FMath::DegreesToRadians(Deg); return (FUp * FMath::Cos(R) + FRight * FMath::Sin(R)).GetSafeNormal(); };
		const float Bs = S * 1.55f * (1.0f - 0.06f * b);   // blooms about 8 cm across, like a real phalaenopsis
		for (const float Deg : { 0.0f, 125.0f, 235.0f })   // three sepals
		{
			FLeafSpec Sp;
			Sp.Length = 2.6f * Bs;
			Sp.Width = 1.1f * Bs;
			Sp.Profile = EProfile::Lance;
			Sp.bVeins = false;
			Sp.Cup = 0.2f;
			Sp.Droop = 0.1f;
			Sp.Color = PetalCol;
			Sp.Finish = EFinish::Petal;
			Leaf(At, (Around(Deg) + Facing * 0.1f).GetSafeNormal(), Facing, Sp);
		}
		for (const float Deg : { 62.0f, 298.0f })          // two broad petals
		{
			FLeafSpec Pt;
			Pt.Length = 2.8f * Bs;
			Pt.Width = 2.6f * Bs;
			Pt.Profile = EProfile::Petal;
			Pt.bVeins = false;
			Pt.Cup = 0.15f;
			Pt.Droop = 0.05f;
			Pt.Color = PetalCol;
			Pt.Finish = EFinish::Petal;
			Leaf(At + Facing * 0.15f, (Around(Deg) + Facing * 0.15f).GetSafeNormal(), Facing, Pt);
		}
		FLeafSpec Lip;                                    // the lip, hanging forward at the bottom
		Lip.Length = 1.8f * Bs;
		Lip.Width = 1.5f * Bs;
		Lip.Profile = EProfile::Petal;
		Lip.bVeins = false;
		Lip.Cup = 0.5f;
		Lip.Droop = 0.1f;
		Lip.Color = LipCol;
		Lip.Finish = EFinish::Petal;
		Leaf(At + Facing * 0.3f, (Around(180.0f) + Facing * 0.5f).GetSafeNormal(), Facing, Lip);
		Blob(At + Facing * 0.5f * Bs, FVector(0.4f, 0.4f, 0.6f) * Bs, FRotationMatrix::MakeFromZ(Facing).ToQuat(), FLinearColor(0.98f, 0.92f, 0.8f), EFinish::Petal, 4);
	}
	for (int32 b = 0; b < 2; ++b)
	{
		Blob(FloraAlong(Spike, 0.96f + 0.04f * b) - FloraUp * 0.6f * S, FVector(0.6f, 0.6f, 0.9f) * S, FRotationMatrix::MakeFromZ(H).ToQuat(),
			FMath::Lerp(FLinearColor(0.45f, 0.6f, 0.3f), PetalCol, 0.4f), EFinish::Petal, 5);
	}
}

void FMarsFloraBuilder::Wheat(const FVector& B, float S, float Yaw)
{
	for (int32 k = 0; k < 12; ++k)
	{
		FLeafSpec L;
		L.Length = Rand(18.0f, 26.0f) * S;
		L.Width = 0.9f * S;
		L.Profile = EProfile::Strap;
		L.bVeins = false;
		L.Droop = 0.9f;
		L.Lift = 0.4f;
		L.Cup = 0.3f;
		L.Color = k % 2 == 0 ? FLinearColor(0.42f, 0.6f, 0.24f) : FLinearColor(0.52f, 0.66f, 0.28f);
		Leaf(B, FloraTilt(FloraHoriz(Yaw + k * 31.0f + Rand(-10.0f, 10.0f)), Rand(15.0f, 35.0f)), FloraUp, L);
	}
	for (int32 st = 0; st < 5; ++st)
	{
		const FVector Lean = FloraHoriz(Yaw + st * 72.0f) * Rand(1.0f, 4.0f) * S;
		const float Height = Rand(30.0f, 38.0f) * S;
		const FVector Top = B + FloraUp * Height + Lean;
		Tube({ B, B + FloraUp * Height * 0.5f + Lean * 0.25f, Top }, 0.22f * S, 0.15f * S, FLinearColor(0.62f, 0.62f, 0.3f), 3);
		const FVector Axis = (Top - (B + FloraUp * Height * 0.5f + Lean * 0.25f)).GetSafeNormal();
		const FVector Across = FVector::CrossProduct(Axis, FloraHoriz(Yaw + st * 72.0f)).GetSafeNormal();
		for (int32 g = 0; g < 8; ++g)
		{
			for (int32 Sd = -1; Sd <= 1; Sd += 2)
			{
				const FVector Gp = Top + Axis * (g * 0.75f * S) + Across * (0.3f * S * Sd);
				const FVector GDir = (Axis + Across * (0.45f * Sd)).GetSafeNormal();
				Blob(Gp, FVector(0.32f, 0.22f, 0.55f) * S, FRotationMatrix::MakeFromZ(GDir).ToQuat(), FLinearColor(0.86f, 0.74f, 0.38f), EFinish::Petal, 4);
				Strip(Gp + GDir * 0.5f * S, Gp + GDir * 3.0f * S, Across, 0.06f * S, FLinearColor(0.8f, 0.72f, 0.42f), true);   // awn
			}
		}
	}
}
