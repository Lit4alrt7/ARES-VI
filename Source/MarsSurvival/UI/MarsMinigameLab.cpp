// Lab tasks of the minigame panel: medicine synthesis, unpacking a sample crate, the scanner check-up.
#include "UI/MarsMinigameWidget.h"

#include "UI/MarsUIStyle.h"
#include "InputCoreTypes.h"
#include "Rendering/DrawElements.h"

namespace
{
	// Synthesis
	constexpr float MglTolerance = 0.04f;
	constexpr float MglSpoil = 0.08f;
	constexpr float MglTempLo = 36.0f;
	constexpr float MglTempHi = 40.0f;
	constexpr float MglPresLo = 180.0f;
	constexpr float MglPresHi = 220.0f;
	constexpr float MglStableNeeded = 4.0f;
	const FLinearColor MglReagent[3] = { FLinearColor(0.2f, 0.65f, 1.0f), FLinearColor(0.9f, 0.25f, 0.75f), FLinearColor(1.0f, 0.7f, 0.15f) };
	const TCHAR* const MglReagentName[3] = { TEXT("1  BASE"), TEXT("2  ACTIVE"), TEXT("3  BUFFER") };
	const float MglArcWidths[3] = { 60.0f, 45.0f, 32.0f };

	FVector2D MglColumn(const FVector2D& P, int32 i)
	{
		return P + FVector2D(90.0f + i * 120.0f, 104.0f);
	}

	float MglWrap(float Deg)
	{
		return FMath::Fmod(FMath::Fmod(Deg, 360.0f) + 360.0f, 360.0f);
	}

	/** Thick arc as a polyline (gauge zones, the cycle ring). */
	TArray<FVector2f> MglArc(const FVector2D& C, float Radius, float FromDeg, float ToDeg, int32 Steps)
	{
		TArray<FVector2f> Pts;
		for (int32 k = 0; k <= Steps; ++k)
		{
			const float A = FMath::DegreesToRadians(FMath::Lerp(FromDeg, ToDeg, static_cast<float>(k) / Steps));
			Pts.Add(FVector2f(C + FVector2D(FMath::Cos(A), FMath::Sin(A)) * Radius));
		}
		return Pts;
	}

	// Unpacking
	const FVector2D MglLidPos(180.0f, 110.0f);
	const FVector2D MglLidSize(400.0f, 230.0f);
	const float MglReleaseTime = 0.7f;
	const float MglPressureAfter[4] = { 0.62f, 0.32f, 0.1f, 0.0f };

	// Scanner
	const FVector2D MglScanTargets[3] = { FVector2D(185.0f, 238.0f), FVector2D(330.0f, 238.0f), FVector2D(455.0f, 242.0f) };
	const TCHAR* const MglScanNames[3] = { TEXT("HEAD"), TEXT("CHEST"), TEXT("ABDOMEN") };
	const TCHAR* const MglChannels[3] = { TEXT("1  VITALS"), TEXT("2  RADIATION"), TEXT("3  PATHOGEN") };
}

// ============================================================================
// Synthesis
// ============================================================================

void UMarsMinigameWidget::SynthesisCycleHit()
{
	const float Rel = MglWrap(Syn.Sweep - Syn.ArcStart);
	if (Rel <= Syn.ArcWidth)
	{
		++Syn.Cycles;
		Beep(1.3f + Syn.Cycles * 0.15f);
		if (Syn.Cycles >= 3)
		{
			Finish(true);
			return;
		}
		Say(FString::Printf(TEXT("CYCLE %d LOCKED"), Syn.Cycles), 1.0f);
		Syn.ArcWidth = MglArcWidths[Syn.Cycles];
	}
	else
	{
		Say(TEXT("CYCLE MISSED - the catalyst didn't engage. Watch the green arc"), 1.6f);
		Beep(0.5f);
	}
	Syn.ArcStart = MglWrap(Syn.Sweep + FMath::FRandRange(120.0f, 240.0f));
}

void UMarsMinigameWidget::TickSynthesis(float Dt)
{
	const FVector2D P = LastPanelPos;
	if (Syn.Stage == 0)
	{
		int32 Pouring = HeldNumber >= 0 && HeldNumber < 3 ? HeldNumber : -1;
		if (bMouseDown)
		{
			for (int32 i = 0; i < 3; ++i)
			{
				const FVector2D V = MglColumn(P, i) + FVector2D(0.0f, 250.0f);
				if (FMath::Abs(Mouse.X - (V.X + 30.0f)) < 34.0f && FMath::Abs(Mouse.Y - (V.Y + 10.0f)) < 22.0f)
				{
					Pouring = i;
				}
			}
		}
		bool bAllIn = true;
		if (bAutoPlay)
		{
			Pouring = -1;
			for (int32 i = 0; i < 3 && Pouring < 0; ++i)
			{
				if (Syn.Fill[i] < Syn.Target[i] - 0.005f)
				{
					Pouring = i;
				}
			}
		}
		if (Pouring >= 0)
		{
			Syn.Fill[Pouring] += 0.3f * Dt;
			if (Syn.Fill[Pouring] > Syn.Target[Pouring] + MglSpoil)
			{
				Syn.Fill[Pouring] = 0.0f;
				Say(FString::Printf(TEXT("%s OVERDOSED - column flushed, dose it again"), MglReagentName[Pouring] + 3), 2.0f);
				Beep(0.45f);
			}
		}
		for (int32 i = 0; i < 3; ++i)
		{
			bAllIn &= FMath::Abs(Syn.Fill[i] - Syn.Target[i]) <= MglTolerance;
		}
		Syn.SealTimer = bAllIn ? Syn.SealTimer + Dt : 0.0f;
		if (bAllIn && bAutoPlay && Syn.SealTimer > 0.5f)
		{
			Syn.Stage = 1;
			Beep(1.5f);
		}
		return;
	}
	if (Syn.Stage == 1)
	{
		// Reactor: the heater sets the temperature (with lag), temperature and venting set the pressure, and
		// the reaction throws the odd exotherm at you.
		if (bAutoPlay)
		{
			const float WantHeater = (38.0f - 18.0f - Syn.Exotherm) / 40.0f;
			Syn.Heater = FMath::Clamp(FMath::FInterpTo(Syn.Heater, WantHeater, Dt, 2.0f), 0.0f, 1.0f);
			const float WantVent = (101.0f + (Syn.Temp - 18.0f) * 5.5f - 200.0f) / 110.0f;
			Syn.Vent = FMath::Clamp(FMath::FInterpTo(Syn.Vent, WantVent, Dt, 3.0f), 0.0f, 1.0f);
		}
		else
		{
			Syn.Heater = FMath::Clamp(Syn.Heater + AxisX * 0.35f * Dt, 0.0f, 1.0f);
			Syn.Vent = FMath::Clamp(Syn.Vent + AxisY * 0.4f * Dt, 0.0f, 1.0f);
		}
		Syn.NextExotherm -= Dt;
		if (Syn.NextExotherm <= 0.0f)
		{
			Syn.NextExotherm = FMath::FRandRange(4.0f, 7.0f);
			Syn.Exotherm += 6.0f;
			Say(TEXT("EXOTHERM - the mix is running hot"), 1.2f);
			Beep(0.7f);
		}
		Syn.Exotherm = FMath::Max(Syn.Exotherm - 1.0f * Dt, 0.0f);
		const float TempGoal = 18.0f + Syn.Heater * 40.0f + Syn.Exotherm;
		Syn.Temp += (TempGoal - Syn.Temp) * 0.6f * Dt + FMath::FRandRange(-0.6f, 0.6f) * Dt;
		const float PresGoal = 101.0f + (Syn.Temp - 18.0f) * 5.5f - Syn.Vent * 110.0f;
		Syn.Pressure += (PresGoal - Syn.Pressure) * 0.8f * Dt + FMath::FRandRange(-3.0f, 3.0f) * Dt;
		const bool bTemp = Syn.Temp >= MglTempLo && Syn.Temp <= MglTempHi;
		const bool bPres = Syn.Pressure >= MglPresLo && Syn.Pressure <= MglPresHi;
		Syn.Stability = bTemp && bPres ? Syn.Stability + Dt : FMath::Max(Syn.Stability - Dt * 0.5f, 0.0f);
		if (Syn.Stability >= MglStableNeeded)
		{
			Syn.Stage = 2;
			Syn.Sweep = 0.0f;
			Beep(1.5f);
			Say(TEXT("REACTOR STABLE - run the synthesis cycles"), 1.6f);
		}
		return;
	}
	// Cycles: a sweep that speeds up each time.
	Syn.Sweep = MglWrap(Syn.Sweep + (150.0f + 40.0f * Syn.Cycles) * Dt);
	if (bAutoPlay && MglWrap(Syn.Sweep - Syn.ArcStart) > Syn.ArcWidth * 0.45f && MglWrap(Syn.Sweep - Syn.ArcStart) < Syn.ArcWidth * 0.6f)
	{
		SynthesisCycleHit();
	}
}

void UMarsMinigameWidget::InputSynthesis(const FKey& Key, bool bDown, bool bRepeat)
{
	if (!bDown || bRepeat || !(Key == EKeys::SpaceBar || Key == EKeys::Enter || Key == EKeys::E))
	{
		return;
	}
	if (Syn.Stage == 0)
	{
		if (Syn.SealTimer > 0.0f)
		{
			Syn.Stage = 1;
			Beep(1.5f);
			Say(TEXT("MIX SEALED - into the reactor"), 1.4f);
		}
		else
		{
			Say(TEXT("NOT YET - every column has to sit on its line"), 1.4f);
			Beep(0.55f);
		}
	}
	else if (Syn.Stage == 2)
	{
		SynthesisCycleHit();
	}
}

void UMarsMinigameWidget::PointerSynthesis(int32 Event, const FVector2D& Local)
{
	if (Event == 0 && Syn.Stage == 2)
	{
		SynthesisCycleHit();
	}
}

void UMarsMinigameWidget::PaintSynthesis(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, const FVector2D& P) const
{
	using namespace MarsUI;
	if (Syn.Stage == 0)
	{
		const float CH = 220.0f;
		FLinearColor MixCol = FLinearColor::Black;
		float MixSum = 0.0f;
		for (int32 i = 0; i < 3; ++i)
		{
			const FVector2D Col = MglColumn(P, i);
			const bool bIn = FMath::Abs(Syn.Fill[i] - Syn.Target[i]) <= MglTolerance;
			// Graduated dosing cylinder: glass, scale ticks, the target line inside its tolerance band.
			Box(Out, Layer, Geo, Col, FVector2D(60.0f, CH), FLinearColor(0.6f, 0.7f, 0.75f, 0.12f));
			Frame(Out, Layer + 1, Geo, Col, FVector2D(60.0f, CH), FLinearColor(0.6f, 0.7f, 0.75f, 0.6f), 1.5f);
			for (int32 t = 1; t < 10; ++t)
			{
				Box(Out, Layer + 1, Geo, Col + FVector2D(0.0f, CH * t / 10.0f), FVector2D(t % 5 == 0 ? 16.0f : 9.0f, 1.0f), FLinearColor(0.7f, 0.75f, 0.8f, 0.6f));
			}
			Box(Out, Layer + 2, Geo, Col + FVector2D(0.0f, CH * (1.0f - Syn.Target[i] - MglTolerance)), FVector2D(60.0f, CH * MglTolerance * 2.0f), FLinearColor(0.1f, 0.7f, 0.25f, 0.3f));
			Box(Out, Layer + 3, Geo, Col + FVector2D(-6.0f, CH * (1.0f - Syn.Target[i])), FVector2D(72.0f, 2.0f), Phosphor);
			const float Fill = FMath::Clamp(Syn.Fill[i], 0.0f, 1.0f);
			Box(Out, Layer + 2, Geo, Col + FVector2D(4.0f, CH * (1.0f - Fill)), FVector2D(52.0f, CH * Fill), MglReagent[i] * FLinearColor(1, 1, 1, 0.85f));
			// Valve and label.
			const FVector2D V = Col + FVector2D(0.0f, 250.0f);
			const bool bOpen = HeldNumber == i || (bMouseDown && FMath::Abs(Mouse.X - (V.X + 30.0f)) < 34.0f && FMath::Abs(Mouse.Y - (V.Y + 10.0f)) < 22.0f);
			Box(Out, Layer + 1, Geo, V, FVector2D(60.0f, 20.0f), bOpen ? MglReagent[i] : FLinearColor(0.2f, 0.21f, 0.23f));
			TextCentered(Out, Layer + 2, Geo, MglReagentName[i], V + FVector2D(30.0f, 26.0f), Mono(8, 120), bIn ? Phosphor : Amber);
			TextCentered(Out, Layer + 2, Geo, FString::Printf(TEXT("%.0f / %.0f mL"), Syn.Fill[i] * 100.0f, Syn.Target[i] * 100.0f), V + FVector2D(30.0f, 40.0f), Mono(7, 120), AmberDim * 1.7f);
			MixCol += MglReagent[i] * Syn.Fill[i];
			MixSum += Syn.Fill[i];
		}
		// Mixing vessel: colour and level follow what you've dosed.
		const FVector2D Fl = P + FVector2D(470.0f, 150.0f);
		Box(Out, Layer, Geo, Fl + FVector2D(70.0f, -40.0f), FVector2D(40.0f, 50.0f), FLinearColor(0.75f, 0.8f, 0.85f, 0.2f));
		Box(Out, Layer, Geo, Fl + FVector2D(0.0f, 10.0f), FVector2D(180.0f, 170.0f), FLinearColor(0.75f, 0.8f, 0.85f, 0.18f));
		Frame(Out, Layer + 1, Geo, Fl + FVector2D(0.0f, 10.0f), FVector2D(180.0f, 170.0f), FLinearColor(0.7f, 0.75f, 0.8f, 0.5f), 1.5f);
		const float Level = FMath::Clamp(MixSum / 1.6f, 0.0f, 1.0f);
		if (MixSum > 0.001f)
		{
			Box(Out, Layer + 2, Geo, Fl + FVector2D(6.0f, 10.0f + 164.0f * (1.0f - Level)), FVector2D(168.0f, 164.0f * Level), (MixCol / MixSum) * FLinearColor(1, 1, 1, 0.8f));
		}
		const float Smallest = FMath::Min3(Syn.Fill[0], Syn.Fill[1], Syn.Fill[2]);
		Text(Out, Layer, Geo, Smallest > 0.02f ? FString::Printf(TEXT("RATIO  %.1f : %.1f : %.1f"), Syn.Fill[0] / Smallest, Syn.Fill[1] / Smallest, Syn.Fill[2] / Smallest)
			: FString(TEXT("RATIO  -- : -- : --  (dose all three)")), Fl + FVector2D(0.0f, 196.0f), Mono(10, 140), Amber);
		const float TSmall = FMath::Min3(Syn.Target[0], Syn.Target[1], Syn.Target[2]);
		Text(Out, Layer, Geo, FString::Printf(TEXT("RECIPE %.1f : %.1f : %.1f"), Syn.Target[0] / TSmall, Syn.Target[1] / TSmall, Syn.Target[2] / TSmall), Fl + FVector2D(0.0f, 216.0f), Mono(10, 140), Phosphor);
		if (Syn.SealTimer > 0.0f)
		{
			Text(Out, Layer, Geo, TEXT("ALL ON THE LINE - SPACE TO SEAL"), Fl + FVector2D(-20.0f, 240.0f), Mono(10, 160), Phosphor);
		}
		return;
	}
	if (Syn.Stage == 1)
	{
		auto Gauge = [&](const FVector2D& C, const TCHAR* Label, float V, float Lo, float Hi, float Min, float Max, const TCHAR* Unit)
		{
			const float R = 78.0f;
			auto AngleOf = [&](float X) { return 150.0f + 240.0f * FMath::Clamp((X - Min) / (Max - Min), 0.0f, 1.0f); };
			Lines(Out, Layer, Geo, MglArc(C, R, 150.0f, 390.0f, 32), FLinearColor(0.25f, 0.26f, 0.28f), 10.0f);
			Lines(Out, Layer + 1, Geo, MglArc(C, R, AngleOf(Lo), AngleOf(Hi), 8), FLinearColor(0.1f, 0.75f, 0.25f), 10.0f);
			Lines(Out, Layer + 1, Geo, MglArc(C, R, AngleOf(Max - (Max - Min) * 0.12f), 390.0f, 6), FLinearColor(0.8f, 0.15f, 0.1f), 10.0f);
			const float A = FMath::DegreesToRadians(AngleOf(V));
			Bar(Out, Layer + 2, Geo, C, C + FVector2D(FMath::Cos(A), FMath::Sin(A)) * (R - 8.0f), FLinearColor::White, 3.0f);
			Box(Out, Layer + 3, Geo, C - FVector2D(5.0f, 5.0f), FVector2D(10.0f, 10.0f), FLinearColor(0.7f, 0.7f, 0.72f));
			const bool bOk = V >= Lo && V <= Hi;
			TextCentered(Out, Layer + 2, Geo, Label, C + FVector2D(0.0f, 24.0f), Mono(9, 140), Amber);
			TextCentered(Out, Layer + 2, Geo, FString::Printf(TEXT("%.0f %s"), V, Unit), C + FVector2D(0.0f, 40.0f), Mono(14, 160), bOk ? Phosphor : Alarm);
		};
		Gauge(P + FVector2D(170.0f, 200.0f), TEXT("TEMPERATURE"), Syn.Temp, MglTempLo, MglTempHi, 0.0f, 80.0f, TEXT("C"));
		Gauge(P + FVector2D(400.0f, 200.0f), TEXT("PRESSURE"), Syn.Pressure, MglPresLo, MglPresHi, 80.0f, 320.0f, TEXT("kPa"));
		// Controls and the reaction vessel bubbling harder as it heats.
		auto Slider = [&](const TCHAR* Label, float V, const FVector2D& At)
		{
			Text(Out, Layer, Geo, Label, At, Mono(8, 120), Amber);
			Box(Out, Layer, Geo, At + FVector2D(0.0f, 16.0f), FVector2D(150.0f, 10.0f), FLinearColor(0.1f, 0.1f, 0.11f));
			Box(Out, Layer + 1, Geo, At + FVector2D(150.0f * V - 3.0f, 12.0f), FVector2D(6.0f, 18.0f), FLinearColor(0.9f, 0.9f, 0.92f));
		};
		Slider(TEXT("HEATER  (A / D)"), Syn.Heater, P + FVector2D(110.0f, 320.0f));
		Slider(TEXT("VENT VALVE  (W / S)"), Syn.Vent, P + FVector2D(340.0f, 320.0f));
		const FVector2D Vs = P + FVector2D(560.0f, 120.0f);
		Box(Out, Layer, Geo, Vs, FVector2D(130.0f, 200.0f), FLinearColor(0.55f, 0.6f, 0.65f, 0.15f));
		Frame(Out, Layer + 1, Geo, Vs, FVector2D(130.0f, 200.0f), FLinearColor(0.6f, 0.65f, 0.7f, 0.6f), 1.5f);
		Box(Out, Layer + 1, Geo, Vs + FVector2D(5.0f, 80.0f), FVector2D(120.0f, 115.0f), FLinearColor(0.55f, 0.35f, 0.75f, 0.7f));
		const int32 Bubbles = 4 + FMath::RoundToInt(FMath::Clamp((Syn.Temp - 20.0f) / 25.0f, 0.0f, 1.0f) * 14.0f);
		for (int32 b = 0; b < Bubbles; ++b)
		{
			const float U = FMath::Frac(Time * (0.5f + 0.08f * b) + b * 0.37f);
			Box(Out, Layer + 2, Geo, Vs + FVector2D(12.0f + FMath::Frac(b * 0.618f) * 100.0f, 190.0f - U * 108.0f), FVector2D(5.0f, 5.0f), FLinearColor(0.85f, 0.8f, 0.95f, 0.8f));
		}
		Text(Out, Layer, Geo, TEXT("STABILITY"), P + FVector2D(110.0f, 372.0f), Mono(8, 120), Amber);
		Box(Out, Layer, Geo, P + FVector2D(210.0f, 374.0f), FVector2D(280.0f, 10.0f), FLinearColor(0.1f, 0.1f, 0.11f));
		Box(Out, Layer + 1, Geo, P + FVector2D(210.0f, 374.0f), FVector2D(280.0f * FMath::Clamp(Syn.Stability / MglStableNeeded, 0.0f, 1.0f), 10.0f), Phosphor);
		return;
	}
	// Cycles.
	const FVector2D C = P + FVector2D(380.0f, 245.0f);
	const float R = 110.0f;
	Lines(Out, Layer, Geo, MglArc(C, R, 0.0f, 360.0f, 48), FLinearColor(0.22f, 0.23f, 0.25f), 14.0f);
	Lines(Out, Layer + 1, Geo, MglArc(C, R, Syn.ArcStart, Syn.ArcStart + Syn.ArcWidth, 12), FLinearColor(0.1f, 0.8f, 0.3f), 14.0f);
	const float A = FMath::DegreesToRadians(Syn.Sweep);
	Bar(Out, Layer + 2, Geo, C, C + FVector2D(FMath::Cos(A), FMath::Sin(A)) * (R + 12.0f), FLinearColor(1.0f, 0.95f, 0.8f), 4.0f);
	Box(Out, Layer + 3, Geo, C - FVector2D(7.0f, 7.0f), FVector2D(14.0f, 14.0f), Amber);
	for (int32 k = 0; k < 3; ++k)
	{
		Box(Out, Layer + 1, Geo, C + FVector2D(-46.0f + k * 34.0f, R + 34.0f), FVector2D(24.0f, 12.0f), k < Syn.Cycles ? Phosphor : FLinearColor(0.2f, 0.21f, 0.23f));
	}
	TextCentered(Out, Layer + 1, Geo, FString::Printf(TEXT("CYCLE %d / 3"), FMath::Min(Syn.Cycles + 1, 3)), C + FVector2D(0.0f, R + 54.0f), Mono(11, 160), Amber);
}

// ============================================================================
// Unpacking
// ============================================================================

FVector2D UMarsMinigameWidget::LatchPos(const FVector2D& P, int32 i) const
{
	const FVector2D L = P + MglLidPos;
	const FVector2D S = MglLidSize;
	switch (i)
	{
	case 0:  return L + FVector2D(28.0f, 28.0f);
	case 1:  return L + FVector2D(S.X - 28.0f, 28.0f);
	case 2:  return L + FVector2D(S.X - 28.0f, S.Y - 28.0f);
	default: return L + FVector2D(28.0f, S.Y - 28.0f);
	}
}

FVector2D UMarsMinigameWidget::SealPoint(const FVector2D& P, float Along) const
{
	// Around the lid, 14 px in from its edge, clockwise from the top-left.
	const FVector2D L = P + MglLidPos + FVector2D(14.0f, 14.0f);
	const FVector2D S = MglLidSize - FVector2D(28.0f, 28.0f);
	const float Perim = 2.0f * (S.X + S.Y);
	float D = FMath::Frac(FMath::Max(Along, 0.0f)) * Perim;
	if (Along >= 1.0f)
	{
		D = Perim;
	}
	if (D <= S.X) { return L + FVector2D(D, 0.0f); }
	D -= S.X;
	if (D <= S.Y) { return L + FVector2D(S.X, D); }
	D -= S.Y;
	if (D <= S.X) { return L + FVector2D(S.X - D, S.Y); }
	D -= S.X;
	return L + FVector2D(0.0f, S.Y - FMath::Min(D, S.Y));
}

void UMarsMinigameWidget::TickUnpacking(float Dt)
{
	const FVector2D P = LastPanelPos;
	if (Unp.Stage == 0)
	{
		int32 Hold = HeldNumber;
		if (bMouseDown)
		{
			for (int32 i = 0; i < 4; ++i)
			{
				if (FVector2D::Distance(Mouse, LatchPos(P, i)) < 26.0f)
				{
					Hold = i;
				}
			}
		}
		if (bAutoPlay)
		{
			Hold = -1;
			if (Unp.ReleaseCount % 2 == 1)
			{
				Hold = (Unp.LastReleased + 2) % 4;
			}
			for (int32 i = 0; i < 4 && Hold < 0; ++i)
			{
				if (!Unp.bReleased[i])
				{
					Hold = i;
				}
			}
		}
		if (Hold < 0 || Hold > 3 || Unp.bReleased[Hold] || Hold != Unp.Holding)
		{
			Unp.HoldTime = 0.0f;
		}
		Unp.Holding = Hold >= 0 && Hold <= 3 && !Unp.bReleased[Hold] ? Hold : -1;
		if (Unp.Holding < 0)
		{
			return;
		}
		Unp.HoldTime += Dt;
		if (Unp.HoldTime < MglReleaseTime)
		{
			return;
		}
		// Crosswise, like torquing a wheel: after one corner comes the opposite one, or the lid racks and binds.
		const bool bMustBeOpposite = Unp.ReleaseCount % 2 == 1;
		if (bMustBeOpposite && Unp.Holding != (Unp.LastReleased + 2) % 4)
		{
			Say(TEXT("LID BINDING - release the corner OPPOSITE the last one"), 1.8f);
			Beep(0.45f);
			Unp.HoldTime = -0.6f;
			return;
		}
		Unp.bReleased[Unp.Holding] = true;
		Unp.LastReleased = Unp.Holding;
		Unp.Pressure = MglPressureAfter[FMath::Min(Unp.ReleaseCount, 3)];
		++Unp.ReleaseCount;
		Unp.Holding = -1;
		Unp.HoldTime = 0.0f;
		Beep(1.1f + 0.15f * Unp.ReleaseCount);
		Say(Unp.ReleaseCount < 4 ? TEXT("LATCH OPEN - pressure venting") : TEXT("ALL LATCHES OPEN - crate equalised"), 1.2f);
		if (Unp.ReleaseCount >= 4)
		{
			Unp.Stage = 1;
		}
		return;
	}
	if (Unp.Stage == 1)
	{
		const bool bWork = bAction || bMouseDown || bAutoPlay;
		if (Unp.Cut < 1.0f)
		{
			// The blade wanders; you hold it in the band while it runs round the seal.
			Unp.DepthVel = FMath::Clamp(Unp.DepthVel + FMath::FRandRange(-1.0f, 1.0f) * 1.2f * Dt, -0.35f, 0.35f) * (1.0f - 0.3f * Dt);
			const float Steer = bAutoPlay ? (0.52f - Unp.Depth) * 3.0f : -AxisY * 0.55f;
			Unp.Depth = FMath::Clamp(Unp.Depth + (Unp.DepthVel * (bWork ? 1.0f : 0.3f) + Steer) * Dt, 0.0f, 1.0f);
			if (!bWork)
			{
				return;
			}
			if (Unp.Depth > 0.82f)
			{
				Unp.Cut = FMath::Max(Unp.Cut - 0.05f * Dt, 0.0f);
				if (FeedbackTime <= 0.0f)
				{
					Say(TEXT("BLADE IN THE LINER - back it off (W)"), 1.2f);
					Beep(0.5f);
				}
			}
			else if (Unp.Depth < 0.22f)
			{
				if (FeedbackTime <= 0.0f)
				{
					Say(TEXT("NOT BITING - lower the blade (S)"), 1.2f);
				}
			}
			else
			{
				Unp.Cut = FMath::Min(Unp.Cut + (Unp.Depth >= 0.38f && Unp.Depth <= 0.66f ? 0.11f : 0.04f) * Dt, 1.0f);
				if (Unp.Cut >= 1.0f)
				{
					Beep(1.4f);
					Say(TEXT("SEAL CUT - peel it back (hold SPACE)"), 1.6f);
				}
			}
			return;
		}
		if (bWork)
		{
			Unp.Peel = FMath::Min(Unp.Peel + 0.8f * Dt, 1.0f);
			if (Unp.Peel >= 1.0f)
			{
				Unp.Stage = 2;
				Beep(1.5f);
				Say(TEXT("SEAL OFF - lift the core out, keep it level"), 1.6f);
			}
		}
		return;
	}
	// Lift the core: it wobbles more the higher it comes, and it is warming the whole time it is out.
	const bool bLift = bAction || bMouseDown || bAutoPlay;
	Unp.BubbleVel += (FMath::FRandRange(-1.0f, 1.0f) * 1.6f * (0.4f + Unp.Lift) - Unp.Bubble * 0.3f) * Dt;
	Unp.BubbleVel *= 1.0f - 0.8f * Dt;
	float Counter = static_cast<float>(-AxisX) * 0.9f;
	if (bAutoPlay)
	{
		Counter = -Unp.Bubble * 2.2f - Unp.BubbleVel * 1.2f;
	}
	else if (bMouseDown)
	{
		Counter += FMath::Clamp((Mouse.X - (P.X + 380.0f)) / 150.0f, -1.0f, 1.0f) * -0.9f;
	}
	Unp.Bubble = FMath::Clamp(Unp.Bubble + (Unp.BubbleVel + Counter) * Dt, -1.0f, 1.0f);
	if (bLift && FMath::Abs(Unp.Bubble) < 0.35f)
	{
		Unp.Lift = FMath::Min(Unp.Lift + 0.22f * Dt, 1.0f);
	}
	if (FMath::Abs(Unp.Bubble) > 0.75f)
	{
		Unp.Lift = FMath::Max(Unp.Lift - 0.3f, 0.0f);
		Unp.Bubble = 0.0f;
		Unp.BubbleVel = 0.0f;
		Say(TEXT("CORE SLIPPING - level it before you lift"), 1.6f);
		Beep(0.45f);
	}
	Unp.CoreTemp = Unp.Lift > 0.0f ? Unp.CoreTemp + 3.2f * Dt : FMath::Max(Unp.CoreTemp - 2.0f * Dt, -78.0f);
	if (Unp.CoreTemp > -45.0f)
	{
		Unp.Lift = 0.0f;
		Unp.CoreTemp = -62.0f;
		Say(TEXT("CORE WARMING - lowered back into the cold well. Faster this time"), 2.0f);
		Beep(0.45f);
	}
	if (Unp.Lift >= 1.0f)
	{
		Finish(true);
	}
}

void UMarsMinigameWidget::InputUnpacking(const FKey& Key, bool bDown, bool bRepeat)
{
	// Held flags (number keys, SPACE, A / D, W / S) drive everything; nothing to do on single presses.
}

void UMarsMinigameWidget::PointerUnpacking(int32 Event, const FVector2D& Local)
{
}

void UMarsMinigameWidget::PaintUnpacking(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, const FVector2D& P) const
{
	using namespace MarsUI;
	const FVector2D L = P + MglLidPos;
	const FVector2D S = MglLidSize;
	const FLinearColor LidHazard(0.95f, 0.72f, 0.08f);
	const FLinearColor LidShell(0.78f, 0.79f, 0.8f);
	if (Unp.Stage < 2)
	{
		// Crate lid from above: hazard band, label screen, latches, the thermal seal.
		Box(Out, Layer, Geo, L - FVector2D(10.0f, 10.0f), S + FVector2D(20.0f, 20.0f), FLinearColor(0.3f, 0.31f, 0.33f));
		Box(Out, Layer + 1, Geo, L, S, LidShell);
		for (int32 k = 0; k < 12; ++k)
		{
			Box(Out, Layer + 2, Geo, L + FVector2D(40.0f + k * 27.0f, S.Y - 26.0f), FVector2D(13.0f, 10.0f), k % 2 == 0 ? LidHazard : FLinearColor(0.08f, 0.08f, 0.09f));
		}
		Box(Out, Layer + 2, Geo, L + FVector2D(S.X * 0.5f - 80.0f, S.Y * 0.5f - 34.0f), FVector2D(160.0f, 54.0f), FLinearColor(0.02f, 0.08f, 0.06f));
		TextCentered(Out, Layer + 3, Geo, TEXT("SAMPLE // KEEP FROZEN"), L + FVector2D(S.X * 0.5f, S.Y * 0.5f - 28.0f), Mono(8, 120), Phosphor);
		TextCentered(Out, Layer + 3, Geo, FString::Printf(TEXT("CORE  %.0f C"), Unp.CoreTemp), L + FVector2D(S.X * 0.5f, S.Y * 0.5f - 8.0f), Mono(11, 140), Phosphor);
		// Seal: cut part dark, the rest a bright foil band; once cut, it peels away from the start.
		for (int32 k = 0; k < 64; ++k)
		{
			const float U0 = k / 64.0f;
			const float U1 = (k + 1) / 64.0f;
			const bool bCut = U1 <= Unp.Cut;
			const bool bPeeled = Unp.Cut >= 1.0f && U0 < Unp.Peel;
			if (bPeeled)
			{
				continue;
			}
			Bar(Out, Layer + 2, Geo, SealPoint(P, U0), SealPoint(P, U1), bCut ? FLinearColor(0.25f, 0.27f, 0.3f) : FLinearColor(0.85f, 0.88f, 0.95f), 5.0f);
		}
		if (Unp.Stage == 1 && Unp.Cut < 1.0f)
		{
			const FVector2D Blade = SealPoint(P, Unp.Cut);
			Box(Out, Layer + 4, Geo, Blade - FVector2D(7.0f, 7.0f), FVector2D(14.0f, 14.0f), FLinearColor(1.0f, 0.55f, 0.15f));
			// Blade depth gauge with the cutting band.
			const FVector2D G = P + FVector2D(620.0f, 110.0f);
			const float GH = 220.0f;
			Text(Out, Layer + 2, Geo, TEXT("BLADE"), G + FVector2D(-6.0f, -16.0f), Mono(8, 120), Amber);
			Box(Out, Layer + 2, Geo, G, FVector2D(26.0f, GH), FLinearColor(0.1f, 0.1f, 0.11f));
			Box(Out, Layer + 3, Geo, G + FVector2D(0.0f, GH * 0.38f), FVector2D(26.0f, GH * 0.28f), FLinearColor(0.1f, 0.7f, 0.25f, 0.45f));
			Box(Out, Layer + 3, Geo, G + FVector2D(0.0f, GH * 0.82f), FVector2D(26.0f, GH * 0.18f), FLinearColor(0.8f, 0.15f, 0.1f, 0.45f));
			Box(Out, Layer + 4, Geo, G + FVector2D(-4.0f, GH * Unp.Depth - 2.0f), FVector2D(34.0f, 4.0f), FLinearColor::White);
			Text(Out, Layer + 2, Geo, TEXT("SHALLOW"), G + FVector2D(34.0f, 0.0f), Mono(7, 100), AmberDim * 1.6f);
			Text(Out, Layer + 2, Geo, TEXT("LINER"), G + FVector2D(34.0f, GH - 12.0f), Mono(7, 100), Alarm);
			Text(Out, Layer + 2, Geo, FString::Printf(TEXT("SEAL  %.0f %%"), Unp.Cut * 100.0f), P + FVector2D(180.0f, 372.0f), Mono(10, 140), Amber);
		}
		else if (Unp.Stage == 1)
		{
			Text(Out, Layer + 2, Geo, FString::Printf(TEXT("PEEL  %.0f %%"), Unp.Peel * 100.0f), P + FVector2D(180.0f, 372.0f), Mono(10, 140), Amber);
		}
		// Latches: clamp bodies, numbers, release progress rings.
		for (int32 i = 0; i < 4; ++i)
		{
			const FVector2D Lp = LatchPos(P, i);
			const bool bOpen = Unp.bReleased[i];
			Box(Out, Layer + 4, Geo, Lp - FVector2D(18.0f, 14.0f), FVector2D(36.0f, 28.0f), bOpen ? FLinearColor(0.25f, 0.26f, 0.28f) : FLinearColor(0.12f, 0.12f, 0.13f));
			Bar(Out, Layer + 5, Geo, Lp - FVector2D(10.0f, 0.0f), Lp + (bOpen ? FVector2D(6.0f, -14.0f) : FVector2D(10.0f, 0.0f)), bOpen ? Phosphor : LidHazard, 6.0f);
			TextCentered(Out, Layer + 6, Geo, FString::FromInt(i + 1), Lp + FVector2D(0.0f, 14.0f), Mono(9, 120), bOpen ? Phosphor : Amber);
			if (Unp.Holding == i && Unp.HoldTime > 0.0f)
			{
				Lines(Out, Layer + 6, Geo, MglArc(Lp, 24.0f, -90.0f, -90.0f + 360.0f * FMath::Clamp(Unp.HoldTime / MglReleaseTime, 0.0f, 1.0f), 16), Phosphor, 3.0f);
			}
		}
		// Pressure gauge.
		const FVector2D Pg = P + FVector2D(60.0f, 120.0f);
		Text(Out, Layer + 2, Geo, TEXT("PRESSURE"), Pg + FVector2D(-12.0f, -16.0f), Mono(8, 120), Amber);
		Box(Out, Layer + 2, Geo, Pg, FVector2D(26.0f, 200.0f), FLinearColor(0.1f, 0.1f, 0.11f));
		Box(Out, Layer + 3, Geo, Pg + FVector2D(3.0f, 200.0f * (1.0f - Unp.Pressure)), FVector2D(20.0f, 200.0f * Unp.Pressure), FMath::Lerp(Phosphor, Alarm, Unp.Pressure));
		Text(Out, Layer + 2, Geo, FString::Printf(TEXT("%.2f bar"), Unp.Pressure), Pg + FVector2D(-10.0f, 206.0f), Mono(8, 120), Amber);
		return;
	}
	// Lifting the core out of its cradle, from the side.
	const FVector2D Well = P + FVector2D(170.0f, 330.0f);
	Box(Out, Layer, Geo, Well, FVector2D(420.0f, 60.0f), FLinearColor(0.2f, 0.22f, 0.25f));
	Box(Out, Layer + 1, Geo, Well + FVector2D(10.0f, 8.0f), FVector2D(400.0f, 10.0f), FLinearColor(0.75f, 0.85f, 0.95f, 0.4f));   // frost
	const float Tilt = Unp.Bubble * 14.0f;
	const float Up = Unp.Lift * 170.0f;
	const FVector2D Cc = P + FVector2D(380.0f, 300.0f - Up);
	const float Rad = FMath::DegreesToRadians(Tilt);
	const FVector2D Axis(FMath::Cos(Rad), FMath::Sin(Rad));
	Bar(Out, Layer + 2, Geo, Cc - Axis * 170.0f, Cc + Axis * 170.0f, FLinearColor(0.55f, 0.7f, 0.85f), 44.0f);         // ice core
	for (int32 b = -3; b <= 3; ++b)
	{
		const FVector2D Bp = Cc + Axis * (b * 45.0f);
		Bar(Out, Layer + 3, Geo, Bp - FVector2D(-Axis.Y, Axis.X) * 20.0f, Bp + FVector2D(-Axis.Y, Axis.X) * 20.0f, FLinearColor(0.75f, 0.85f, 0.95f), 2.0f);   // layering
	}
	for (int32 s = -1; s <= 1; s += 2)
	{
		const FVector2D Hand = Cc + Axis * (s * 150.0f) + FVector2D(0.0f, 22.0f);
		Box(Out, Layer + 4, Geo, Hand - FVector2D(14.0f, 6.0f), FVector2D(28.0f, 16.0f), FLinearColor(0.66f, 0.66f, 0.64f));     // gloves
		Bar(Out, Layer + 3, Geo, Hand, Hand + FVector2D(s * 30.0f, 90.0f), FLinearColor(0.85f, 0.85f, 0.83f), 14.0f);            // forearms
	}
	// Bubble level and the core temperature.
	const FVector2D Lv = P + FVector2D(230.0f, 96.0f);
	Box(Out, Layer + 2, Geo, Lv, FVector2D(300.0f, 22.0f), FLinearColor(0.1f, 0.12f, 0.1f));
	Box(Out, Layer + 3, Geo, Lv + FVector2D(150.0f - 300.0f * 0.35f * 0.5f, 0.0f), FVector2D(300.0f * 0.35f, 22.0f), FLinearColor(0.1f, 0.6f, 0.25f, 0.4f));
	Box(Out, Layer + 4, Geo, Lv + FVector2D(150.0f + Unp.Bubble * 140.0f - 10.0f, 4.0f), FVector2D(20.0f, 14.0f), FLinearColor(0.9f, 1.0f, 0.7f));
	Text(Out, Layer + 2, Geo, TEXT("LEVEL"), Lv + FVector2D(-52.0f, 4.0f), Mono(8, 120), Amber);
	Text(Out, Layer + 2, Geo, FString::Printf(TEXT("LIFT %.0f %%     CORE %.0f C  (limit -45)"), Unp.Lift * 100.0f, Unp.CoreTemp), P + FVector2D(230.0f, 130.0f), Mono(9, 140),
		Unp.CoreTemp > -55.0f ? Alarm : Phosphor);
}

// ============================================================================
// Scanner
// ============================================================================

FVector2D UMarsMinigameWidget::ScanTarget(const FVector2D& P) const
{
	const FVector2D Base = MglScanTargets[FMath::Clamp(Scan.TargetIndex, 0, 2)];
	// You breathe; the marker rides your chest.
	return P + Base + FVector2D(FMath::Sin(Time * 0.9f) * 10.0f, FMath::Sin(Time * 1.7f) * 7.0f);
}

void UMarsMinigameWidget::ConfirmReading(int32 Channel)
{
	if (Scan.Stage != 2 || Channel < 0 || Channel > 2 || Scan.bConfirmed[Channel])
	{
		return;
	}
	if (Scan.SettleFor[Channel] > 0.0f)
	{
		Scan.bConfirmed[Channel] = true;
		Beep(1.3f + 0.15f * Channel);
		if (Scan.bConfirmed[0] && Scan.bConfirmed[1] && Scan.bConfirmed[2])
		{
			Finish(true);
		}
	}
	else
	{
		Scan.SettleIn[Channel] += 0.8f;
		Say(TEXT("NOISE - wait for the trace to settle (it turns green)"), 1.4f);
		Beep(0.5f);
	}
}

void UMarsMinigameWidget::TickScanner(float Dt)
{
	const FVector2D P = LastPanelPos;
	if (Scan.Stage == 0)
	{
		if (!Scan.bReticleInit)
		{
			Scan.bReticleInit = true;
			Scan.Reticle = FVector2D(560.0f, 150.0f);
		}
		const FVector2D Target = ScanTarget(P) - P;
		if (bAutoPlay)
		{
			const FVector2D To = Target - Scan.Reticle;
			Scan.Reticle += To.GetSafeNormal() * FMath::Min(To.Size(), 260.0f * Dt);
		}
		else
		{
			Scan.Reticle += FVector2D(AxisX, -AxisY) * 170.0f * Dt;
		}
		Scan.Reticle.X = FMath::Clamp(Scan.Reticle.X, 40.0f, PanelSize().X - 40.0f);
		Scan.Reticle.Y = FMath::Clamp(Scan.Reticle.Y, 90.0f, PanelSize().Y - 60.0f);
		const bool bOn = FVector2D::Distance(Scan.Reticle, Target) < 16.0f;
		Scan.Align = bOn ? Scan.Align + Dt : FMath::Max(Scan.Align - Dt * 0.6f, 0.0f);
		if (Scan.Align >= 1.2f)
		{
			Scan.Align = 0.0f;
			Beep(1.2f + 0.15f * Scan.TargetIndex);
			if (++Scan.TargetIndex >= 3)
			{
				Scan.Stage = 1;
				Scan.TargetIndex = 2;
				Say(TEXT("BEAMS ALIGNED - calibrate the sensor"), 1.6f);
			}
		}
		return;
	}
	if (Scan.Stage == 1)
	{
		if (bAutoPlay)
		{
			Scan.Freq = FMath::FInterpConstantTo(Scan.Freq, Scan.TargetFreq, Dt, 0.35f);
			Scan.Gain = FMath::FInterpConstantTo(Scan.Gain, Scan.TargetGain, Dt, 0.35f);
		}
		else
		{
			Scan.Freq = FMath::Clamp(Scan.Freq + AxisX * 0.3f * Dt, 0.0f, 1.0f);
			Scan.Gain = FMath::Clamp(Scan.Gain + AxisY * 0.35f * Dt, 0.05f, 1.0f);
		}
		const bool bLocked = FMath::Abs(Scan.Freq - Scan.TargetFreq) < 0.03f && FMath::Abs(Scan.Gain - Scan.TargetGain) < 0.06f;
		Scan.Lock = bLocked ? Scan.Lock + Dt : FMath::Max(Scan.Lock - Dt * 2.0f, 0.0f);
		if (Scan.Lock >= 1.5f)
		{
			Scan.Stage = 2;
			Beep(1.5f);
			Say(TEXT("SENSOR LOCKED - confirm each reading as it settles"), 1.8f);
		}
		return;
	}
	for (int32 c = 0; c < 3; ++c)
	{
		if (Scan.bConfirmed[c])
		{
			continue;
		}
		if (Scan.SettleFor[c] > 0.0f)
		{
			Scan.SettleFor[c] -= Dt;
			if (bAutoPlay && Scan.SettleFor[c] < 0.6f)
			{
				ConfirmReading(c);
			}
			if (Scan.SettleFor[c] <= 0.0f)
			{
				Scan.SettleIn[c] = FMath::FRandRange(1.2f, 2.6f);
			}
		}
		else
		{
			Scan.SettleIn[c] -= Dt;
			if (Scan.SettleIn[c] <= 0.0f)
			{
				Scan.SettleFor[c] = 0.9f;
			}
		}
	}
}

void UMarsMinigameWidget::InputScanner(const FKey& Key, bool bDown, bool bRepeat)
{
	if (!bDown || bRepeat)
	{
		return;
	}
	if (Key == EKeys::One) { ConfirmReading(0); }
	if (Key == EKeys::Two) { ConfirmReading(1); }
	if (Key == EKeys::Three) { ConfirmReading(2); }
}

void UMarsMinigameWidget::PointerScanner(int32 Event, const FVector2D& Local)
{
	const FVector2D P = LastPanelPos;
	if (Scan.Stage == 0 && Event == 2)
	{
		Scan.Reticle = Local - P;
		Scan.bReticleInit = true;
	}
	if (Scan.Stage == 2 && Event == 0)
	{
		for (int32 c = 0; c < 3; ++c)
		{
			const FVector2D Bx = P + FVector2D(110.0f, 110.0f + c * 92.0f);
			if (Local.X >= Bx.X && Local.X <= Bx.X + 540.0f && Local.Y >= Bx.Y && Local.Y <= Bx.Y + 76.0f)
			{
				ConfirmReading(c);
			}
		}
	}
}

void UMarsMinigameWidget::PaintScanner(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, const FVector2D& P) const
{
	using namespace MarsUI;
	const FLinearColor ScanBeam(0.35f, 0.85f, 1.0f);
	if (Scan.Stage == 0)
	{
		// You on the scanner bed, from above: scan grid, body outline, three stations along the body.
		const FVector2D Bed = P + FVector2D(90.0f, 160.0f);
		Box(Out, Layer, Geo, Bed, FVector2D(580.0f, 160.0f), FLinearColor(0.85f, 0.88f, 0.9f, 0.12f));
		for (int32 g = 1; g < 12; ++g)
		{
			Box(Out, Layer + 1, Geo, Bed + FVector2D(g * 48.0f, 0.0f), FVector2D(1.0f, 160.0f), ScanBeam * FLinearColor(1, 1, 1, 0.12f));
		}
		const FLinearColor ScanBody(0.75f, 0.78f, 0.8f, 0.55f);
		Box(Out, Layer + 1, Geo, P + FVector2D(160.0f, 214.0f), FVector2D(50.0f, 48.0f), ScanBody);       // head
		Box(Out, Layer + 1, Geo, P + FVector2D(212.0f, 194.0f), FVector2D(200.0f, 88.0f), ScanBody);      // torso
		Box(Out, Layer + 1, Geo, P + FVector2D(232.0f, 178.0f), FVector2D(160.0f, 14.0f), ScanBody);      // arms
		Box(Out, Layer + 1, Geo, P + FVector2D(232.0f, 284.0f), FVector2D(160.0f, 14.0f), ScanBody);
		Box(Out, Layer + 1, Geo, P + FVector2D(412.0f, 206.0f), FVector2D(220.0f, 30.0f), ScanBody);      // legs
		Box(Out, Layer + 1, Geo, P + FVector2D(412.0f, 242.0f), FVector2D(220.0f, 30.0f), ScanBody);
		for (int32 t = 0; t < 3; ++t)
		{
			const bool bDone = t < Scan.TargetIndex;
			const FVector2D Tp = t == Scan.TargetIndex ? ScanTarget(P) : P + MglScanTargets[t];
			Lines(Out, Layer + 2, Geo, MglArc(Tp, 12.0f, 0.0f, 360.0f, 16), bDone ? Phosphor : (t == Scan.TargetIndex ? Amber : AmberDim), 2.0f);
			TextCentered(Out, Layer + 2, Geo, MglScanNames[t], Tp + FVector2D(0.0f, 18.0f), Mono(7, 120), bDone ? Phosphor : Amber);
		}
		// Two emitters converge on the crosshair.
		const FVector2D Rt = P + Scan.Reticle;
		Bar(Out, Layer + 3, Geo, P + FVector2D(60.0f, 110.0f), Rt, ScanBeam * FLinearColor(1, 1, 1, 0.6f), 2.0f);
		Bar(Out, Layer + 3, Geo, P + FVector2D(700.0f, 360.0f), Rt, ScanBeam * FLinearColor(1, 1, 1, 0.6f), 2.0f);
		Lines(Out, Layer + 4, Geo, MglArc(Rt, 18.0f, 0.0f, 360.0f, 20), ScanBeam, 2.0f);
		Bar(Out, Layer + 4, Geo, Rt - FVector2D(26.0f, 0.0f), Rt + FVector2D(26.0f, 0.0f), ScanBeam, 1.0f);
		Bar(Out, Layer + 4, Geo, Rt - FVector2D(0.0f, 26.0f), Rt + FVector2D(0.0f, 26.0f), ScanBeam, 1.0f);
		if (Scan.Align > 0.0f)
		{
			Lines(Out, Layer + 5, Geo, MglArc(Rt, 24.0f, -90.0f, -90.0f + 360.0f * FMath::Clamp(Scan.Align / 1.2f, 0.0f, 1.0f), 20), Phosphor, 3.0f);
		}
		Text(Out, Layer + 2, Geo, FString::Printf(TEXT("ALIGN  %s   (%d / 3)"), MglScanNames[FMath::Clamp(Scan.TargetIndex, 0, 2)], FMath::Min(Scan.TargetIndex + 1, 3)),
			P + FVector2D(90.0f, 340.0f), Mono(10, 140), Amber);
		return;
	}
	if (Scan.Stage == 1)
	{
		const FVector2D Scope = P + FVector2D(60.0f, 100.0f);
		const FVector2D SS(640.0f, 230.0f);
		Box(Out, Layer, Geo, Scope, SS, FLinearColor(0.01f, 0.03f, 0.05f));
		for (int32 g = 1; g < 8; ++g)
		{
			Box(Out, Layer + 1, Geo, Scope + FVector2D(g * SS.X / 8.0f, 0), FVector2D(1.0f, SS.Y), ScanBeam * FLinearColor(1, 1, 1, 0.12f));
		}
		auto Wave = [&](float F, float G, const FLinearColor& Col, float Thick)
		{
			TArray<FVector2f> Pts;
			for (int32 x = 0; x <= 160; ++x)
			{
				const float U = x / 160.0f;
				const float Yv = FMath::Sin((U * (2.0f + F * 10.0f) + Time * 0.6f) * 2.0f * PI) * SS.Y * 0.45f * G;
				Pts.Add(FVector2f(Scope + FVector2D(U * SS.X, SS.Y * 0.5f + Yv)));
			}
			Lines(Out, Layer + 2, Geo, Pts, Col, Thick);
		};
		const bool bClose = FMath::Abs(Scan.Freq - Scan.TargetFreq) < 0.03f && FMath::Abs(Scan.Gain - Scan.TargetGain) < 0.06f;
		Wave(Scan.TargetFreq, Scan.TargetGain, FLinearColor(0.3f, 0.55f, 0.7f, 0.55f), 3.0f);
		Wave(Scan.Freq, Scan.Gain, bClose ? Phosphor : ScanBeam, 2.0f);
		const FVector2D Rd = P + FVector2D(60.0f, 348.0f);
		Text(Out, Layer, Geo, FString::Printf(TEXT("FREQ %5.1f MHz   GAIN %3.0f %%     LOCK"), 40.0f + Scan.Freq * 80.0f, Scan.Gain * 100.0f), Rd, Mono(10, 140), Amber);
		Box(Out, Layer, Geo, Rd + FVector2D(360.0f, 2.0f), FVector2D(280.0f, 12.0f), FLinearColor(0.1f, 0.1f, 0.11f));
		Box(Out, Layer + 1, Geo, Rd + FVector2D(360.0f, 2.0f), FVector2D(280.0f * FMath::Clamp(Scan.Lock / 1.5f, 0.0f, 1.0f), 12.0f), Phosphor);
		return;
	}
	for (int32 c = 0; c < 3; ++c)
	{
		const FVector2D Bx = P + FVector2D(110.0f, 110.0f + c * 92.0f);
		const bool bDone = Scan.bConfirmed[c];
		const bool bSettled = bDone || Scan.SettleFor[c] > 0.0f;
		Box(Out, Layer, Geo, Bx, FVector2D(540.0f, 76.0f), bSettled ? FLinearColor(0.02f, 0.16f, 0.06f) : FLinearColor(0.05f, 0.06f, 0.07f));
		Frame(Out, Layer + 1, Geo, Bx, FVector2D(540.0f, 76.0f), bDone ? Phosphor : (bSettled ? Phosphor * FLinearColor(1, 1, 1, 0.7f) : AmberDim), bDone ? 2.0f : 1.0f);
		Text(Out, Layer + 2, Geo, MglChannels[c], Bx + FVector2D(14.0f, 10.0f), Mono(10, 140), bSettled ? Phosphor : Amber);
		FString Shown = Scan.Readout[c];
		if (!bSettled)
		{
			// Noise: the numbers churn until the trace settles (labels like "SpO2" stay put).
			for (int32 k = 0; k < Shown.Len(); ++k)
			{
				if (FChar::IsDigit(Shown[k]) && (k == 0 || !FChar::IsAlpha(Shown[k - 1])))
				{
					Shown[k] = static_cast<TCHAR>(TEXT('0') + FMath::RandRange(0, 9));
				}
			}
		}
		Text(Out, Layer + 2, Geo, Shown, Bx + FVector2D(14.0f, 36.0f), Mono(12, 140), bSettled ? Phosphor : AmberDim * 1.8f);
		TArray<FVector2f> Trace;
		for (int32 x = 0; x <= 40; ++x)
		{
			const float N = bSettled ? FMath::Sin(x * 0.6f + Time * 3.0f) * 3.0f : FMath::FRandRange(-12.0f, 12.0f);
			Trace.Add(FVector2f(Bx + FVector2D(380.0f + x * 3.8f, 40.0f + N)));
		}
		Lines(Out, Layer + 2, Geo, Trace, bSettled ? Phosphor : ScanBeam * FLinearColor(1, 1, 1, 0.6f), 1.5f);
		if (bDone)
		{
			Text(Out, Layer + 2, Geo, TEXT("CONFIRMED"), Bx + FVector2D(380.0f, 10.0f), Mono(8, 120), Phosphor);
		}
	}
}
