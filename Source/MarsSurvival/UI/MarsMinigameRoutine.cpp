// Routine tasks of the minigame panel: watering the flowers, running on the treadmill.
#include "UI/MarsMinigameWidget.h"

#include "UI/MarsUIStyle.h"
#include "World/MarsWateringCan.h"
#include "InputCoreTypes.h"
#include "Rendering/DrawElements.h"

namespace
{
	// Watering
	constexpr float MgrBandLo = 0.55f;
	constexpr float MgrBandHi = 0.8f;
	constexpr float MgrFlood = 0.93f;
	constexpr float MgrSettle = 1.5f;
	constexpr float MgrMaxTilt = 75.0f;
	constexpr float MgrGravity = 700.0f;
	// The can's pivot travels CanX 0..1 over [MgrCanX0, MgrCanX0 + MgrCanTravel]; its stream lands about
	// MgrThrow to the right of the pivot, so the pots sit where every one of them can be reached.
	constexpr float MgrCanX0 = 60.0f;
	constexpr float MgrCanTravel = 660.0f;
	constexpr float MgrThrow = 200.0f;
	constexpr float MgrPlanterX0 = 220.0f;
	constexpr float MgrPlanterW = 520.0f;
	constexpr float MgrSoilY = 362.0f;

	float MgrPotX(int32 i)
	{
		return 290.0f + 130.0f * i;
	}

	float MgrFlow(float Tilt)
	{
		return FMath::Clamp((Tilt - 28.0f) / 40.0f, 0.0f, 1.0f);
	}

	FVector2D MgrRotate(const FVector2D& V, float Deg)
	{
		const float R = FMath::DegreesToRadians(Deg);
		return FVector2D(V.X * FMath::Cos(R) - V.Y * FMath::Sin(R), V.X * FMath::Sin(R) + V.Y * FMath::Cos(R));
	}

	struct FMgrFlower { FLinearColor Outer; FLinearColor Inner; int32 Petals; float Len; };
	const FMgrFlower MgrFlowers[4] =
	{
		{ FLinearColor(0.86f, 0.1f, 0.45f), FLinearColor(0.7f, 0.06f, 0.35f), 12, 20.0f },   // zinnia
		{ FLinearColor(0.98f, 0.5f, 0.06f), FLinearColor(0.98f, 0.7f, 0.1f), 16, 15.0f },    // marigold
		{ FLinearColor(0.92f, 0.2f, 0.06f), FLinearColor(0.98f, 0.62f, 0.1f), 5, 18.0f },    // nasturtium
		{ FLinearColor(0.98f, 0.8f, 0.16f), FLinearColor(0.95f, 0.62f, 0.1f), 12, 19.0f },   // yellow zinnia
	};
	const TCHAR* const MgrFlowerNames[4] = { TEXT("ZINNIA"), TEXT("MARIGOLD"), TEXT("NASTURTIUM"), TEXT("ZINNIA") };

	// Running
	constexpr float MgrZoneLo = 130.0f;
	constexpr float MgrZoneHi = 160.0f;
	constexpr float MgrRedline = 172.0f;
	constexpr float MgrStrideWindow = 0.12f;   // seconds either side of the beat
}

// ============================================================================
// Watering
// ============================================================================

FVector2D UMarsMinigameWidget::CanPivot(const FVector2D& P) const
{
	if (Wat.Refill >= 0.0f)
	{
		return P + FVector2D(70.0f, 150.0f);   // over at the tap
	}
	return P + FVector2D(MgrCanX0 + MgrCanTravel * Wat.CanX, 165.0f);
}

FVector2D UMarsMinigameWidget::RoseDir() const
{
	return MgrRotate(FVector2D(76.0f, -54.0f).GetSafeNormal(), Wat.Tilt);
}

FVector2D UMarsMinigameWidget::RosePoint(const FVector2D& P) const
{
	return CanPivot(P) + MgrRotate(FVector2D(108.0f, -41.0f), Wat.Tilt);
}

float UMarsMinigameWidget::StreamLandingX(const FVector2D& P, float SoilY) const
{
	const float Flow = MgrFlow(Wat.Tilt);
	if (Flow <= 0.0f || Wat.Water <= 0.0f || Wat.Refill >= 0.0f)
	{
		return -1.0f;
	}
	const FVector2D R0 = RosePoint(P);
	const FVector2D D = RoseDir();
	const float Speed = 90.0f + 160.0f * Flow;
	const float B = D.Y * Speed;
	const float Disc = B * B + 2.0f * MgrGravity * (SoilY - R0.Y);
	if (Disc < 0.0f)
	{
		return -1.0f;
	}
	const float T = (-B + FMath::Sqrt(Disc)) / MgrGravity;
	return R0.X + D.X * Speed * T;
}

void UMarsMinigameWidget::TickWatering(float Dt)
{
	const FVector2D P = LastPanelPos;
	bool bPour = bAction || bMouseDown;

	if (bAutoPlay)
	{
		int32 Want = -1;
		for (int32 i = 0; i < 4 && Want < 0; ++i)
		{
			if (Wat.Settled[i] < MgrSettle && Wat.Moisture[i] < 0.66f && Wat.Flooded[i] <= 0.0f)
			{
				Want = i;
			}
		}
		bPour = false;
		if (Wat.Water < 0.08f && Wat.Refill < 0.0f)
		{
			Wat.Refill = 0.0f;
		}
		else if (Want >= 0 && Wat.Refill < 0.0f)
		{
			const float Goal = P.X + MgrPotX(Want);
			const float Land = Wat.LandX >= 0.0f ? Wat.LandX : CanPivot(P).X + MgrThrow;
			Wat.CanX = FMath::Clamp(Wat.CanX + FMath::Clamp((Goal - Land) / MgrCanTravel, -0.5f, 0.5f) * 3.0f * Dt, 0.0f, 1.0f);
			bPour = FMath::Abs(Goal - Land) < 40.0f || Wat.Tilt > 30.0f;
		}
		if (bPour && Wat.Tilt > 50.0f)
		{
			bPour = false;   // hold a steady ~50 degree pour
			Wat.Tilt = 50.0f;
		}
	}
	else if (AxisX != 0)
	{
		Wat.bMouseAim = false;
		Wat.CanX = FMath::Clamp(Wat.CanX + AxisX * 0.45f * Dt, 0.0f, 1.0f);
	}
	else if (Wat.bMouseAim)
	{
		// The stream lands under the cursor.
		Wat.CanX = FMath::Clamp((Mouse.X - P.X - MgrCanX0 - MgrThrow) / MgrCanTravel, 0.0f, 1.0f);
	}

	// Refilling at the tap.
	if (Wat.Refill >= 0.0f)
	{
		Wat.Refill += Dt;
		Wat.Tilt = FMath::Max(Wat.Tilt - 150.0f * Dt, 0.0f);
		Wat.Water = FMath::Min(Wat.Water + Dt / 1.6f, 1.0f);
		if (Wat.Refill >= 1.6f)
		{
			Wat.Refill = -1.0f;
			Beep(1.3f);
		}
	}
	else
	{
		Wat.Tilt = bPour ? FMath::Min(Wat.Tilt + 80.0f * Dt, MgrMaxTilt) : FMath::Max(Wat.Tilt - 150.0f * Dt, 0.0f);
	}

	float Flow = Wat.Water > 0.0f ? MgrFlow(Wat.Tilt) : 0.0f;
	if (Flow > 0.0f && Wat.Refill < 0.0f)
	{
		Wat.Water = FMath::Max(Wat.Water - Flow * 0.14f * Dt, 0.0f);
		if (Wat.Water <= 0.0f)
		{
			Say(TEXT("CAN EMPTY - press R to refill it at the tap"), 2.2f);
			Beep(0.6f);
			Flow = 0.0f;
		}
	}
	Wat.LandX = StreamLandingX(P, P.Y + MgrSoilY);
	if (HeldCan.IsValid())
	{
		HeldCan->SetPourTilt(Wat.Tilt / MgrMaxTilt);
	}

	bool bAllDone = true;
	for (int32 i = 0; i < 4; ++i)
	{
		const bool bHit = Flow > 0.0f && Wat.LandX >= 0.0f && FMath::Abs(Wat.LandX - (P.X + MgrPotX(i))) < 50.0f;
		if (Wat.Flooded[i] > 0.0f)
		{
			Wat.Flooded[i] -= Dt;
			Wat.Moisture[i] = FMath::Max(Wat.Moisture[i] - 0.09f * Dt, 0.7f);
		}
		else
		{
			Wat.Moisture[i] = FMath::Max(Wat.Moisture[i] - 0.012f * Dt, 0.0f);   // the grow lights are warm
		}
		if (bHit)
		{
			float Gain = Flow * 0.38f * Dt;
			if (Flow > 0.8f)
			{
				Gain *= 0.6f;   // most of a gush runs straight off
				if (FeedbackTime <= 0.0f)
				{
					Say(TEXT("TOO FAST - you're washing the soil out. Ease the can back"), 1.6f);
				}
			}
			else if (Flow >= 0.25f && Flow <= 0.65f)
			{
				Wat.SteadyTime += Dt;
			}
			Wat.Moisture[i] += Gain;
			if (Wat.Moisture[i] > MgrFlood && Wat.Flooded[i] <= 0.0f)
			{
				Wat.Moisture[i] = 0.97f;
				Wat.Flooded[i] = 2.0f;
				Wat.Settled[i] = 0.0f;
				Say(TEXT("POT FLOODED - the roots are drowning, let it drain"), 2.0f);
				Beep(0.5f);
			}
		}
		const bool bInBand = Wat.Flooded[i] <= 0.0f && Wat.Moisture[i] >= MgrBandLo && Wat.Moisture[i] <= MgrBandHi;
		const bool bWasSettled = Wat.Settled[i] >= MgrSettle;
		Wat.Settled[i] = bInBand ? FMath::Min(Wat.Settled[i] + Dt, MgrSettle + 1.0f) : FMath::Max(Wat.Settled[i] - Dt * 0.5f, 0.0f);
		if (!bWasSettled && Wat.Settled[i] >= MgrSettle)
		{
			Beep(1.4f + i * 0.12f);
		}
		bAllDone &= Wat.Settled[i] >= MgrSettle;
	}
	if (Flow > 0.0f && Wat.LandX >= 0.0f)
	{
		bool bOnAPot = false;
		for (int32 i = 0; i < 4; ++i)
		{
			bOnAPot |= FMath::Abs(Wat.LandX - (P.X + MgrPotX(i))) < 50.0f;
		}
		if (!bOnAPot && FeedbackTime <= 0.0f)
		{
			Say(TEXT("MISSED - that's the shelf. Aim over a pot"), 1.2f);
		}
	}
	if (bAllDone)
	{
		Finish(true);
	}
}

void UMarsMinigameWidget::InputWatering(const FKey& Key, bool bDown, bool bRepeat)
{
	if (bDown && !bRepeat && Key == EKeys::R && Wat.Refill < 0.0f && Wat.Water < 0.98f)
	{
		Wat.Refill = 0.0f;
		Say(TEXT("REFILLING AT THE TAP..."), 1.6f);
		Beep(1.0f);
	}
}

void UMarsMinigameWidget::PointerWatering(int32 Event, const FVector2D& Local)
{
	if (Event == 2 && Local.X > LastPanelPos.X && Local.X < LastPanelPos.X + PanelSize().X)
	{
		Wat.bMouseAim = true;
	}
}

void UMarsMinigameWidget::PaintWatering(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, const FVector2D& P) const
{
	using namespace MarsUI;
	// Bio-Dome bay: violet grow bar, white wall panels, a steel shelf.
	Box(Out, Layer, Geo, P + FVector2D(20.0f, 76.0f), FVector2D(720.0f, 300.0f), FLinearColor(0.07f, 0.08f, 0.09f));
	for (int32 k = 1; k < 6; ++k)
	{
		Box(Out, Layer, Geo, P + FVector2D(20.0f + k * 120.0f, 76.0f), FVector2D(1.0f, 300.0f), FLinearColor(0.12f, 0.13f, 0.14f));
	}
	Box(Out, Layer + 1, Geo, P + FVector2D(40.0f, 82.0f), FVector2D(680.0f, 6.0f), FLinearColor(0.6f, 0.3f, 1.0f, 0.85f));
	Box(Out, Layer, Geo, P + FVector2D(40.0f, 88.0f), FVector2D(680.0f, 40.0f), FLinearColor(0.35f, 0.18f, 0.6f, 0.08f));
	Box(Out, Layer + 1, Geo, P + FVector2D(MgrPlanterX0 - 10.0f, 420.0f), FVector2D(MgrPlanterW + 20.0f, 8.0f), FLinearColor(0.45f, 0.46f, 0.48f));
	// The tap (refills).
	Box(Out, Layer + 1, Geo, P + FVector2D(30.0f, 96.0f), FVector2D(10.0f, 40.0f), FLinearColor(0.5f, 0.52f, 0.55f));
	Box(Out, Layer + 1, Geo, P + FVector2D(30.0f, 96.0f), FVector2D(40.0f, 8.0f), FLinearColor(0.5f, 0.52f, 0.55f));
	Text(Out, Layer + 1, Geo, TEXT("TAP"), P + FVector2D(26.0f, 140.0f), Mono(7, 120), AmberDim * 1.6f);

	// Pots and flowers: greener, taller and fuller as they drink; droopy when dry or drowned.
	for (int32 i = 0; i < 4; ++i)
	{
		const float X = P.X + MgrPotX(i);
		const float SoilY = P.Y + MgrSoilY;
		const float M = Wat.Moisture[i];
		const bool bFlood = Wat.Flooded[i] > 0.0f;
		const bool bDone = Wat.Settled[i] >= MgrSettle;
		const float Health = bFlood ? 0.35f : FMath::Clamp(1.0f - FMath::Abs(M - 0.66f) * 2.4f, 0.15f, 1.0f);
		const float Wilt = 1.0f - Health;
		const FMgrFlower& F = MgrFlowers[i];
		const FLinearColor LeafC = FMath::Lerp(FLinearColor(0.55f, 0.48f, 0.18f), FLinearColor(0.2f, 0.62f, 0.22f), Health);
		const float Sway = FMath::Sin(Time * 1.2f + i * 1.7f) * 2.5f;
		const float StemH = 70.0f + 42.0f * Health;
		const float Lean = Wilt * 26.0f * (i % 2 == 0 ? 1.0f : -1.0f);
		const FVector2D Base(X, SoilY);
		const FVector2D Mid(X + Lean * 0.3f + Sway * 0.5f, SoilY - StemH * 0.55f);
		const FVector2D Top(X + Lean + Sway, SoilY - StemH + Wilt * 18.0f);
		Lines(Out, Layer + 2, Geo, { FVector2f(Base), FVector2f(Mid), FVector2f(Top) }, LeafC * 0.75f, 4.0f);
		for (int32 l = 0; l < 3; ++l)
		{
			const float T = 0.22f + 0.22f * l;
			const FVector2D At = FMath::Lerp(Base, Mid, FMath::Min(T * 1.8f, 1.0f));
			const float Side = l % 2 == 0 ? 1.0f : -1.0f;
			const float Len = 10.0f + 18.0f * Health;
			Bar(Out, Layer + 2, Geo, At, At + FVector2D(Side * Len, -Len * (0.55f - Wilt * 0.7f)), LeafC, 9.0f);
			Bar(Out, Layer + 3, Geo, At, At + FVector2D(Side * Len * 0.8f, -Len * (0.45f - Wilt * 0.7f)), LeafC * 1.25f, 2.0f);   // midrib
		}
		// Flower head: outer and inner petal rings, a disc; squashed and tipped when wilting.
		const float PetalLen = F.Len * (0.55f + 0.45f * Health);
		for (int32 Ring = 0; Ring < 2; ++Ring)
		{
			const int32 N = Ring == 0 ? F.Petals : FMath::Max(F.Petals - 4, 5);
			const float L = PetalLen * (Ring == 0 ? 1.0f : 0.62f);
			for (int32 k = 0; k < N; ++k)
			{
				const float A = 2.0f * PI * k / N + Ring * 0.3f + Wilt * 0.8f;
				const FVector2D Dir(FMath::Cos(A), FMath::Sin(A) * (1.0f - 0.45f * Wilt) + Wilt * 0.5f);
				Bar(Out, Layer + 3 + Ring, Geo, Top, Top + Dir * L, (Ring == 0 ? F.Outer : F.Inner) * (0.55f + 0.45f * Health), Ring == 0 ? 8.0f : 7.0f);
			}
		}
		Box(Out, Layer + 5, Geo, Top - FVector2D(5.0f, 5.0f), FVector2D(10.0f, 10.0f), FLinearColor(0.45f, 0.28f, 0.06f));
		// Pot: tapered (three bands), rim, soil (dark and glossy when wet, a puddle when flooded).
		for (int32 b = 0; b < 3; ++b)
		{
			const float Wd = 104.0f - b * 10.0f;
			Box(Out, Layer + 4, Geo, FVector2D(X - Wd * 0.5f, SoilY + 2.0f + b * 18.0f), FVector2D(Wd, 19.0f), FLinearColor(0.68f, 0.34f, 0.2f) * (1.0f - b * 0.08f));
		}
		Box(Out, Layer + 5, Geo, FVector2D(X - 56.0f, SoilY - 4.0f), FVector2D(112.0f, 8.0f), FLinearColor(0.74f, 0.38f, 0.22f));
		const FLinearColor Soil = FMath::Lerp(FLinearColor(0.42f, 0.3f, 0.2f), FLinearColor(0.12f, 0.08f, 0.05f), FMath::Clamp(M * 1.3f, 0.0f, 1.0f));
		Box(Out, Layer + 5, Geo, FVector2D(X - 50.0f, SoilY - 3.0f), FVector2D(100.0f, 4.0f), Soil);
		if (bFlood)
		{
			Box(Out, Layer + 6, Geo, FVector2D(X - 48.0f, SoilY - 6.0f), FVector2D(96.0f, 3.0f), FLinearColor(0.3f, 0.55f, 0.95f, 0.85f));
		}
		// Moisture gauge beside the pot.
		const FVector2D G(X + 60.0f, SoilY - 60.0f);
		const float GH = 112.0f;
		Box(Out, Layer + 4, Geo, G, FVector2D(9.0f, GH), FLinearColor(0.1f, 0.1f, 0.11f));
		Box(Out, Layer + 5, Geo, G + FVector2D(0, GH * (1.0f - MgrBandHi)), FVector2D(9.0f, GH * (MgrBandHi - MgrBandLo)), FLinearColor(0.1f, 0.6f, 0.2f, 0.55f));
		Box(Out, Layer + 5, Geo, G + FVector2D(0, GH * (1.0f - MgrFlood)), FVector2D(9.0f, 2.0f), Alarm);
		const float Fill = FMath::Clamp(M, 0.0f, 1.0f);
		Box(Out, Layer + 6, Geo, G + FVector2D(2.0f, GH * (1.0f - Fill)), FVector2D(5.0f, GH * Fill), FLinearColor(0.25f, 0.55f, 1.0f, 0.9f));
		TextCentered(Out, Layer + 6, Geo, bDone ? FString(TEXT("WATERED")) : FString::Printf(TEXT("%s %.0f%%"), MgrFlowerNames[i], M * 100.0f),
			FVector2D(X, SoilY + 64.0f - 10.0f), Mono(7, 120), bDone ? Phosphor : (bFlood ? Alarm : Amber));
	}

	// The watering can, tilted about its handle; water streams from the rose under gravity.
	const FVector2D C = CanPivot(P);
	auto At = [&](float X, float Yv) { return C + MgrRotate(FVector2D(X, Yv), Wat.Tilt); };
	const FLinearColor CanGreen(0.16f, 0.45f, 0.24f);
	const FLinearColor CanGreenDark(0.1f, 0.3f, 0.16f);
	const FLinearColor BrassC(0.85f, 0.6f, 0.18f);
	Bar(Out, Layer + 8, Geo, At(-34.0f, 2.0f), At(34.0f, 2.0f), CanGreen, 56.0f);                                       // tank
	Bar(Out, Layer + 9, Geo, At(-34.0f, -14.0f), At(34.0f, -14.0f), CanGreenDark, 3.0f);                                // seam
	Bar(Out, Layer + 9, Geo, At(-34.0f, 18.0f), At(34.0f, 18.0f), CanGreenDark, 3.0f);                                  // seam
	Bar(Out, Layer + 8, Geo, At(-28.0f, -29.0f), At(28.0f, -29.0f), CanGreen * 0.9f, 10.0f);                            // shoulder
	Bar(Out, Layer + 8, Geo, At(26.0f, 18.0f), At(104.0f, -38.0f), CanGreen, 8.0f);                                    // spout
	const FVector2D RoseC = At(108.0f, -41.0f);
	const FVector2D Across = MgrRotate(FVector2D(54.0f, 76.0f).GetSafeNormal(), Wat.Tilt);
	Bar(Out, Layer + 9, Geo, RoseC - Across * 10.0f, RoseC + Across * 10.0f, BrassC, 8.0f);                           // rose
	Lines(Out, Layer + 8, Geo, { FVector2f(At(-22.0f, -30.0f)), FVector2f(At(-12.0f, -54.0f)), FVector2f(At(12.0f, -54.0f)), FVector2f(At(22.0f, -30.0f)) }, CanGreen, 5.0f);
	Bar(Out, Layer + 9, Geo, At(-10.0f, -54.0f), At(10.0f, -54.0f), FLinearColor(0.05f, 0.05f, 0.06f), 7.0f);       // grip
	Lines(Out, Layer + 8, Geo, { FVector2f(At(-34.0f, -18.0f)), FVector2f(At(-52.0f, -4.0f)), FVector2f(At(-34.0f, 18.0f)) }, CanGreen, 5.0f);
	// Level window on the tank.
	const float Lvl = FMath::Clamp(Wat.Water, 0.0f, 1.0f);
	Bar(Out, Layer + 9, Geo, At(-6.0f, 24.0f), At(-6.0f, -20.0f), FLinearColor(0.05f, 0.08f, 0.1f), 7.0f);
	Bar(Out, Layer + 10, Geo, At(-6.0f, 24.0f), At(-6.0f, 24.0f - 44.0f * Lvl), FLinearColor(0.3f, 0.6f, 1.0f), 5.0f);

	const float Flow = Wat.Water > 0.0f && Wat.Refill < 0.0f ? MgrFlow(Wat.Tilt) : 0.0f;
	if (Flow > 0.0f)
	{
		const FVector2D D = RoseDir();
		const float Speed = 90.0f + 160.0f * Flow;
		const int32 Drops = 10 + FMath::RoundToInt(Flow * 22.0f);
		for (int32 d = 0; d < Drops; ++d)
		{
			// Each droplet is somewhere along the arc; spread grows with the flow (a gush sprays).
			const float Age = FMath::Frac(Time * 2.4f + d * 0.618f) * 0.9f;
			const float Spread = (FMath::Frac(d * 0.37f) - 0.5f) * (6.0f + 26.0f * Flow * Flow);
			FVector2D Pt = RoseC + D * Speed * Age + FVector2D(Spread * 0.3f, 0.5f * MgrGravity * Age * Age) + Across * Spread * 0.25f;
			if (Pt.Y > P.Y + MgrSoilY)
			{
				continue;
			}
			Box(Out, Layer + 11, Geo, Pt, FVector2D(2.5f, 5.0f), FLinearColor(0.55f, 0.78f, 1.0f, 0.85f));
		}
		if (Wat.LandX >= 0.0f)
		{
			Box(Out, Layer + 11, Geo, FVector2D(Wat.LandX - 12.0f, P.Y + MgrSoilY - 5.0f), FVector2D(24.0f, 3.0f), FLinearColor(0.55f, 0.78f, 1.0f, 0.7f));
		}
	}

	// Flow gauge: the steady band is what the plants like.
	const FVector2D FG = P + FVector2D(PanelSize().X - 34.0f, 96.0f);
	const float FH = 150.0f;
	Text(Out, Layer + 6, Geo, TEXT("FLOW"), FG + FVector2D(-8.0f, -14.0f), Mono(7, 120), Amber);
	Box(Out, Layer + 6, Geo, FG, FVector2D(12.0f, FH), FLinearColor(0.1f, 0.1f, 0.11f));
	Box(Out, Layer + 7, Geo, FG + FVector2D(0, FH * (1.0f - 0.65f)), FVector2D(12.0f, FH * 0.4f), FLinearColor(0.1f, 0.6f, 0.2f, 0.55f));
	Box(Out, Layer + 7, Geo, FG, FVector2D(12.0f, FH * 0.2f), FLinearColor(0.7f, 0.12f, 0.08f, 0.5f));
	Box(Out, Layer + 8, Geo, FG + FVector2D(2.0f, FH * (1.0f - Flow)), FVector2D(8.0f, FH * Flow), FLinearColor(0.3f, 0.6f, 1.0f));
	Text(Out, Layer + 6, Geo, Flow > 0.8f ? TEXT("GUSH") : (Flow >= 0.25f ? TEXT("STEADY") : (Flow > 0.0f ? TEXT("TRICKLE") : TEXT("--"))),
		FG + FVector2D(-22.0f, FH + 6.0f), Mono(7, 120), Flow > 0.8f ? Alarm : (Flow >= 0.25f ? Phosphor : AmberDim * 1.6f));
	Text(Out, Layer + 6, Geo, FString::Printf(TEXT("CAN %.0f%%"), Lvl * 100.0f), FG + FVector2D(-30.0f, FH + 20.0f), Mono(7, 120), Lvl < 0.15f ? Alarm : Amber);
}

// ============================================================================
// Running
// ============================================================================

float UMarsMinigameWidget::BeatInterval() const
{
	const float Cadence = 90.0f + (Run.Speed - 5.0f) * 7.0f;   // strides per minute rise with belt speed
	return 60.0f / FMath::Clamp(Cadence, 80.0f, 160.0f);
}

void UMarsMinigameWidget::TickRunning(float Dt)
{
	const float Interval = BeatInterval();
	Run.BeatAcc += Dt / Interval;
	if (bAutoPlay)
	{
		Run.Speed = FMath::FInterpTo(Run.Speed, 9.5f, Dt, 1.0f);
		const int32 Nearest = FMath::RoundToInt(Run.BeatAcc);
		if (Nearest != Run.LastAutoBeat && FMath::Abs(Run.BeatAcc - Nearest) * Interval < 0.03f)
		{
			Run.LastAutoBeat = Nearest;
			Stride(Run.bNextLeft);
		}
	}
	else
	{
		Run.Speed = FMath::Clamp(Run.Speed + AxisY * 3.0f * Dt, 4.0f, 16.0f);
	}
	// Heart rate chases the effort; the cardio zone is where the conditioning happens.
	const float TargetHr = 68.0f + Run.Speed * 9.6f;
	Run.HeartRate += (TargetHr - Run.HeartRate) * 0.45f * Dt;
	if (Run.HeartRate > MgrRedline)
	{
		Run.Stamina -= 0.09f * Dt;
		if (FeedbackTime <= 0.0f)
		{
			Say(TEXT("REDLINE - ease the belt down (S) before you gas out"), 1.6f);
		}
	}
	else if (Run.HeartRate >= MgrZoneLo)
	{
		Run.Stamina -= 0.012f * Dt;
	}
	else
	{
		Run.Stamina = FMath::Min(Run.Stamina + 0.05f * Dt, 1.0f);
	}
	if (Run.Stamina <= 0.0f)
	{
		Run.Stamina = 0.25f;
		Run.Speed = FMath::Max(Run.Speed - 3.0f, 5.0f);
		Say(TEXT("GASSED - the belt slows to let you recover"), 2.0f);
		Beep(0.45f);
	}
	Run.Distance += Run.Speed / 3.6f * Dt;
	Run.HrSample += Dt;
	if (Run.HrSample >= 0.25f)
	{
		Run.HrSample = 0.0f;
		Run.HrHistory[Run.HrHead] = Run.HeartRate;
		Run.HrHead = (Run.HrHead + 1) % static_cast<int32>(UE_ARRAY_COUNT(Run.HrHistory));
	}
	Run.LastHit = FMath::Max(Run.LastHit - Dt * 2.0f, 0.0f);
	if (Run.Conditioning >= 1.0f)
	{
		Finish(true);
	}
}

void UMarsMinigameWidget::Stride(bool bLeftFoot)
{
	const float Interval = BeatInterval();
	const float Frac = Run.BeatAcc - FMath::RoundToFloat(Run.BeatAcc);
	const float OffSeconds = FMath::Abs(Frac) * Interval;
	if (bLeftFoot != Run.bNextLeft)
	{
		Run.Conditioning = FMath::Max(Run.Conditioning - 0.02f, 0.0f);
		Run.HeartRate += 4.0f;
		Say(TEXT("WRONG FOOT - alternate A / D"), 1.0f);
		Beep(0.5f);
		return;
	}
	if (OffSeconds <= MgrStrideWindow)
	{
		const float Quality = 1.0f - OffSeconds / MgrStrideWindow;
		const bool bZone = Run.HeartRate >= MgrZoneLo && Run.HeartRate <= MgrZoneHi;
		const float Gain = bZone ? 0.034f : (Run.HeartRate < MgrZoneLo ? 0.012f : 0.004f);
		Run.Conditioning = FMath::Min(Run.Conditioning + Gain * (0.6f + 0.4f * Quality), 1.0f);
		Run.LastHit = Quality;
		++Run.GoodSteps;
		Run.bNextLeft = !Run.bNextLeft;
		Beep(1.0f + 0.4f * Quality);
	}
	else
	{
		Run.Conditioning = FMath::Max(Run.Conditioning - 0.015f, 0.0f);
		Run.HeartRate += 2.0f;
		Say(TEXT("OFF THE BEAT - stumble"), 1.0f);
		Beep(0.55f);
	}
}

void UMarsMinigameWidget::InputRunning(const FKey& Key, bool bDown, bool bRepeat)
{
	if (!bDown || bRepeat)
	{
		return;
	}
	if (Key == EKeys::A || Key == EKeys::Left)
	{
		Stride(true);
	}
	else if (Key == EKeys::D || Key == EKeys::Right)
	{
		Stride(false);
	}
}

void UMarsMinigameWidget::PaintRunning(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, const FVector2D& P) const
{
	using namespace MarsUI;
	// Stride lane: beats scroll into the hit line, labelled with the foot that is due.
	const FVector2D Lane = P + FVector2D(40.0f, 84.0f);
	const float LaneW = 680.0f;
	Box(Out, Layer, Geo, Lane, FVector2D(LaneW, 56.0f), FLinearColor(0.06f, 0.07f, 0.08f));
	const float HitX = Lane.X + 100.0f;
	Box(Out, Layer + 1, Geo, FVector2D(HitX - 14.0f, Lane.Y), FVector2D(28.0f, 56.0f), FLinearColor(0.15f, 0.5f, 0.2f, 0.25f + 0.4f * Run.LastHit));
	Box(Out, Layer + 2, Geo, FVector2D(HitX - 1.0f, Lane.Y - 6.0f), FVector2D(2.0f, 68.0f), Phosphor);
	const float PxPerBeat = 105.0f;
	for (int32 b = 0; b < 7; ++b)
	{
		const float BeatIndex = FMath::FloorToFloat(Run.BeatAcc) + b;
		const float X = HitX + (BeatIndex - Run.BeatAcc) * PxPerBeat;
		if (X < Lane.X + 6.0f || X > Lane.X + LaneW - 10.0f)
		{
			continue;
		}
		const bool bLeft = (FMath::RoundToInt(BeatIndex - FMath::RoundToFloat(Run.BeatAcc)) % 2 == 0) == Run.bNextLeft;
		Box(Out, Layer + 2, Geo, FVector2D(X - 12.0f, Lane.Y + 11.0f), FVector2D(24.0f, 34.0f), bLeft ? FLinearColor(0.3f, 0.7f, 1.0f) : FLinearColor(1.0f, 0.62f, 0.2f));
		TextCentered(Out, Layer + 3, Geo, bLeft ? TEXT("A") : TEXT("D"), FVector2D(X, Lane.Y + 18.0f), Mono(11, 100), FLinearColor::Black);
	}

	// Runner on the belt: slats stream past at the belt speed, legs swing with the stride.
	const FVector2D Belt = P + FVector2D(70.0f, 380.0f);
	Box(Out, Layer, Geo, Belt, FVector2D(330.0f, 14.0f), FLinearColor(0.12f, 0.12f, 0.13f));
	Box(Out, Layer, Geo, Belt + FVector2D(-10.0f, 14.0f), FVector2D(350.0f, 10.0f), FLinearColor(0.3f, 0.31f, 0.33f));
	Box(Out, Layer, Geo, Belt + FVector2D(300.0f, -150.0f), FVector2D(8.0f, 150.0f), FLinearColor(0.35f, 0.36f, 0.38f));    // console post
	Box(Out, Layer, Geo, Belt + FVector2D(270.0f, -160.0f), FVector2D(60.0f, 20.0f), FLinearColor(0.2f, 0.21f, 0.23f));
	for (int32 s = 0; s < 11; ++s)
	{
		const float Sx = FMath::Fmod(s * 30.0f - Time * 28.0f * Run.Speed, 330.0f);
		Box(Out, Layer + 1, Geo, Belt + FVector2D(Sx < 0.0f ? Sx + 330.0f : Sx, 2.0f), FVector2D(4.0f, 10.0f), FLinearColor(0.25f, 0.25f, 0.27f));
	}
	const float Phase = Run.BeatAcc * PI;
	const float Swing = FMath::Sin(Phase) * 28.0f;
	const float Bob = FMath::Abs(FMath::Cos(Phase)) * 6.0f;
	const FLinearColor SuitC(0.85f, 0.85f, 0.83f);
	const FVector2D Hip = Belt + FVector2D(150.0f, -88.0f - Bob);
	Box(Out, Layer + 2, Geo, Hip + FVector2D(-16.0f, -98.0f), FVector2D(32.0f, 32.0f), SuitC);                             // head
	Box(Out, Layer + 2, Geo, Hip + FVector2D(-20.0f, -62.0f), FVector2D(40.0f, 62.0f), SuitC);                             // torso
	Lines(Out, Layer + 2, Geo, { FVector2f(Hip + FVector2D(-6, 0)), FVector2f(Hip + FVector2D(-6 + Swing * 0.6f, 44)), FVector2f(Hip + FVector2D(-6 + Swing, 88 + Bob)) }, SuitC, 10.0f);
	Lines(Out, Layer + 1, Geo, { FVector2f(Hip + FVector2D(6, 0)), FVector2f(Hip + FVector2D(6 - Swing * 0.6f, 44)), FVector2f(Hip + FVector2D(6 - Swing, 88 + Bob)) }, SuitC * 0.75f, 10.0f);
	Lines(Out, Layer + 3, Geo, { FVector2f(Hip + FVector2D(0, -56)), FVector2f(Hip + FVector2D(-Swing * 0.7f, -28)), FVector2f(Hip + FVector2D(-Swing * 0.5f + 12, -10)) }, SuitC * 0.9f, 8.0f);

	// Readouts: speed, heart rate (zone coloured) with its trace, stamina and conditioning.
	const FVector2D Rd = P + FVector2D(440.0f, 160.0f);
	const bool bZone = Run.HeartRate >= MgrZoneLo && Run.HeartRate <= MgrZoneHi;
	const FLinearColor HrCol = Run.HeartRate > MgrRedline ? Alarm : (bZone ? Phosphor : Amber);
	Text(Out, Layer, Geo, FString::Printf(TEXT("BELT  %.1f km/h"), Run.Speed), Rd, Mono(14, 160), Amber);
	Text(Out, Layer, Geo, FString::Printf(TEXT("HR    %.0f bpm"), Run.HeartRate), Rd + FVector2D(0, 26), Mono(14, 160), HrCol);
	Text(Out, Layer, Geo, Run.HeartRate > MgrRedline ? TEXT("REDLINE") : (bZone ? TEXT("CARDIO ZONE") : (Run.HeartRate < MgrZoneLo ? TEXT("BELOW ZONE - speed up (W)") : TEXT("HIGH - ease off (S)"))),
		Rd + FVector2D(0, 50), Mono(8, 120), HrCol);
	const FVector2D Gr = Rd + FVector2D(0, 70);
	const FVector2D GS(270.0f, 70.0f);
	auto HrY = [&](float Hr) { return Gr.Y + GS.Y * (1.0f - FMath::Clamp((Hr - 80.0f) / 110.0f, 0.0f, 1.0f)); };
	Box(Out, Layer, Geo, Gr, GS, FLinearColor(0.05f, 0.06f, 0.06f));
	Box(Out, Layer + 1, Geo, FVector2D(Gr.X, HrY(MgrZoneHi)), FVector2D(GS.X, HrY(MgrZoneLo) - HrY(MgrZoneHi)), FLinearColor(0.1f, 0.6f, 0.2f, 0.25f));
	Box(Out, Layer + 1, Geo, FVector2D(Gr.X, HrY(MgrRedline)), FVector2D(GS.X, 1.5f), Alarm * FLinearColor(1, 1, 1, 0.6f));
	TArray<FVector2f> Trace;
	const int32 NumHr = static_cast<int32>(UE_ARRAY_COUNT(Run.HrHistory));
	for (int32 k = 0; k < NumHr; ++k)
	{
		const float Hr = Run.HrHistory[(Run.HrHead + k) % NumHr];
		Trace.Add(FVector2f(Gr.X + GS.X * k / (NumHr - 1), HrY(Hr)));
	}
	Lines(Out, Layer + 2, Geo, Trace, HrCol, 1.5f);
	auto Meter = [&](const TCHAR* Label, float V, const FVector2D& At, const FLinearColor& Col)
	{
		Text(Out, Layer, Geo, Label, At, Mono(8, 120), Amber);
		Box(Out, Layer, Geo, At + FVector2D(120.0f, 2.0f), FVector2D(150.0f, 10.0f), FLinearColor(0.1f, 0.1f, 0.11f));
		Box(Out, Layer + 1, Geo, At + FVector2D(120.0f, 2.0f), FVector2D(150.0f * FMath::Clamp(V, 0.0f, 1.0f), 10.0f), Col);
	};
	Meter(TEXT("STAMINA"), Run.Stamina, Rd + FVector2D(0, 152), FMath::Lerp(Alarm, Phosphor, Run.Stamina));
	Meter(TEXT("CONDITIONING"), Run.Conditioning, Rd + FVector2D(0, 172), Phosphor);
	Text(Out, Layer, Geo, FString::Printf(TEXT("DISTANCE %.0f m   STRIDES %d   0.38 g  //  HARNESS 62 kg"), Run.Distance, Run.GoodSteps), Rd + FVector2D(0, 196), Mono(7, 120), AmberDim * 1.6f);
}
