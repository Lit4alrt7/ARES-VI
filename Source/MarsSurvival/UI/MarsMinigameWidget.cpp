#include "UI/MarsMinigameWidget.h"

#include "Audio/MarsAudioManager.h"
#include "Player/MarsCharacter.h"
#include "Player/PlayerBiometricsComponent.h"
#include "UI/MarsUIStyle.h"
#include "World/MarsWateringCan.h"
#include "InputCoreTypes.h"
#include "Rendering/DrawElements.h"

namespace
{
	const FLinearColor MgWireColors[4] = { FLinearColor(1.0f, 0.15f, 0.1f), FLinearColor(0.15f, 0.45f, 1.0f), FLinearColor(1.0f, 0.85f, 0.1f), FLinearColor(0.85f, 0.2f, 1.0f) };
}

void UMarsMinigameWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetIsFocusable(true);
	SetVisibility(ESlateVisibility::Visible);
}

void UMarsMinigameWidget::Setup(EMarsMinigame InGame, const FString& InTitle)
{
	Game = InGame;
	Title = InTitle;
	Time = 0.0f;
	DoneTimer = -1.0f;
	Wat = FWatering();
	Run = FRunning();
	Syn = FSynthesis();
	Wire = FWiring();
	Unp = FUnpacking();
	Scan = FScanner();

	// Wiring: shuffle the right-hand terminals so the board is never solved in place.
	for (int32 i = 3; i > 0; --i)
	{
		Swap(Wire.RightOrder[i], Wire.RightOrder[FMath::RandRange(0, i)]);
	}
	if (Wire.RightOrder[0] == 0 && Wire.RightOrder[1] == 1 && Wire.RightOrder[2] == 2 && Wire.RightOrder[3] == 3)
	{
		Swap(Wire.RightOrder[0], Wire.RightOrder[2]);
	}
	// Synthesis: the recipe ratio differs per compound (seeded by the title, so a drug is always mixed the same way).
	FRandomStream Recipe(static_cast<int32>(GetTypeHash(InTitle) & 0x7fffffff));
	float Parts[3] = { 0.78f, 0.5f, 0.26f };
	for (int32 i = 2; i > 0; --i)
	{
		Swap(Parts[i], Parts[Recipe.RandRange(0, i)]);
	}
	for (int32 i = 0; i < 3; ++i)
	{
		Syn.Target[i] = FMath::Clamp(Parts[i] + Recipe.FRandRange(-0.05f, 0.05f), 0.15f, 0.85f);
	}
	Syn.ArcStart = FMath::FRandRange(0.0f, 300.0f);
	// Scanner: a fresh calibration target and your own numbers on the readouts.
	Scan.TargetFreq = FMath::FRandRange(0.35f, 0.85f);
	Scan.Freq = Scan.TargetFreq > 0.6f ? 0.15f : 0.9f;
	Scan.TargetGain = FMath::FRandRange(0.45f, 0.9f);
	Scan.Gain = Scan.TargetGain > 0.7f ? 0.2f : 0.95f;
	Scan.Readout[0] = TEXT("HR --   SpO2 --");
	Scan.Readout[1] = TEXT("DOSE --   RATE --");
	Scan.Readout[2] = TEXT("BIO-LOAD --   STAGE -");
	if (const AMarsCharacter* C = Cast<AMarsCharacter>(GetOwningPlayerPawn()))
	{
		if (const UPlayerBiometricsComponent* Bio = C->GetBiometrics())
		{
			Scan.Readout[0] = FString::Printf(TEXT("HR %.0f bpm   SpO2 %.0f %%   MetHb %.1f %%"), Bio->HeartRateBpm, Bio->EffectiveO2SaturationPct, Bio->MethemoglobinPercentage);
			Scan.Readout[1] = FString::Printf(TEXT("DOSE %.0f mSv   RATE %.2f mSv/h"), Bio->RadiationDoseMsv, Bio->CurrentDoseRateMsvPerHour);
			Scan.Readout[2] = FString::Printf(TEXT("BIO-LOAD %.2f   STAGE %d"), Bio->ExtremophileBioLoad, Bio->GetStageIndex());
		}
	}
	for (float& H : Run.HrHistory)
	{
		H = Run.HeartRate;
	}
}

void UMarsMinigameWidget::SetHeldCan(AMarsWateringCan* Can)
{
	HeldCan = Can;
}

void UMarsMinigameWidget::Beep(float Pitch) const
{
	if (const AMarsCharacter* C = Cast<AMarsCharacter>(GetOwningPlayerPawn()))
	{
		if (UMarsAudioManager* Audio = C->GetAudioManager())
		{
			Audio->PlayUIBeep(Pitch);
		}
	}
}

void UMarsMinigameWidget::Say(const FString& Text, float Seconds)
{
	Feedback = Text;
	FeedbackTime = Seconds;
}

void UMarsMinigameWidget::Finish(bool bSuccess)
{
	if (!bSuccess)
	{
		OnFinished.Broadcast(false);
		return;
	}
	if (DoneTimer < 0.0f)
	{
		DoneTimer = 0.0f;
		Beep(1.8f);
	}
}

FVector2D UMarsMinigameWidget::PanelPos(const FVector2D& Size) const
{
	return (Size - PanelSize()) * 0.5f;
}

void UMarsMinigameWidget::Lines(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, const TArray<FVector2f>& Pts, const FLinearColor& Col, float Thickness)
{
	FSlateDrawElement::MakeLines(Out, Layer, Geo.ToPaintGeometry(), Pts, ESlateDrawEffect::None, Col, true, Thickness);
}

void UMarsMinigameWidget::Bar(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, const FVector2D& A, const FVector2D& B, const FLinearColor& Col, float Thickness)
{
	Lines(Out, Layer, Geo, { FVector2f(A), FVector2f(B) }, Col, Thickness);
}

// ----------------------------------------------------------------------------
// Tick and input routing
// ----------------------------------------------------------------------------

void UMarsMinigameWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (!HasKeyboardFocus())
	{
		SetKeyboardFocus();
	}
	const float Dt = FMath::Min(InDeltaTime, 0.05f);
	Time += Dt;
	FeedbackTime = FMath::Max(FeedbackTime - Dt, 0.0f);
	if (DoneTimer >= 0.0f)
	{
		DoneTimer += Dt;
		if (DoneTimer > 0.9f)
		{
			DoneTimer = -100.0f;
			OnFinished.Broadcast(true);
		}
		return;
	}
	switch (Game)
	{
	case EMarsMinigame::Watering:  TickWatering(Dt); break;
	case EMarsMinigame::Running:   TickRunning(Dt); break;
	case EMarsMinigame::Synthesis: TickSynthesis(Dt); break;
	case EMarsMinigame::Wiring:    TickWiring(Dt); break;
	case EMarsMinigame::Unpacking: TickUnpacking(Dt); break;
	case EMarsMinigame::Scanner:   TickScanner(Dt); break;
	}
}

void UMarsMinigameWidget::OnInput(const FKey& Key, bool bDown, bool bRepeat)
{
	// Shared "held" state: action, two axes, number keys.
	if (Key == EKeys::SpaceBar || Key == EKeys::E || Key == EKeys::Enter)
	{
		bAction = bDown;
	}
	if (Key == EKeys::A || Key == EKeys::Left)
	{
		AxisX = bDown ? -1 : (AxisX == -1 ? 0 : AxisX);
	}
	if (Key == EKeys::D || Key == EKeys::Right)
	{
		AxisX = bDown ? 1 : (AxisX == 1 ? 0 : AxisX);
	}
	if (Key == EKeys::W || Key == EKeys::Up)
	{
		AxisY = bDown ? 1 : (AxisY == 1 ? 0 : AxisY);
	}
	if (Key == EKeys::S || Key == EKeys::Down)
	{
		AxisY = bDown ? -1 : (AxisY == -1 ? 0 : AxisY);
	}
	const FKey Numbers[4] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four };
	for (int32 i = 0; i < 4; ++i)
	{
		if (Key == Numbers[i])
		{
			HeldNumber = bDown ? i : (HeldNumber == i ? -1 : HeldNumber);
		}
	}
	switch (Game)
	{
	case EMarsMinigame::Watering:  InputWatering(Key, bDown, bRepeat); break;
	case EMarsMinigame::Running:   InputRunning(Key, bDown, bRepeat); break;
	case EMarsMinigame::Synthesis: InputSynthesis(Key, bDown, bRepeat); break;
	case EMarsMinigame::Wiring:    InputWiring(Key, bDown, bRepeat); break;
	case EMarsMinigame::Unpacking: InputUnpacking(Key, bDown, bRepeat); break;
	case EMarsMinigame::Scanner:   InputScanner(Key, bDown, bRepeat); break;
	}
}

void UMarsMinigameWidget::OnPointer(int32 Event, const FVector2D& Local)
{
	// Slate re-sends the cursor position as a "move" even when the mouse is still; such moves carry nothing and
	// used to snap the scanner reticle back to a parked cursor, fighting WASD steering (and the self-playing test
	// mode, which ignores moves altogether).
	if (Event == 2 && (bAutoPlay || FVector2D::DistSquared(Local, Mouse) < 0.25f))
	{
		return;
	}
	Mouse = Local;
	if (Event == 0)
	{
		bMouseDown = true;
	}
	else if (Event == 1)
	{
		bMouseDown = false;
	}
	switch (Game)
	{
	case EMarsMinigame::Watering:  PointerWatering(Event, Local); break;
	case EMarsMinigame::Synthesis: PointerSynthesis(Event, Local); break;
	case EMarsMinigame::Wiring:    PointerWiring(Event, Local); break;
	case EMarsMinigame::Unpacking: PointerUnpacking(Event, Local); break;
	case EMarsMinigame::Scanner:   PointerScanner(Event, Local); break;
	default: break;
	}
}

FReply UMarsMinigameWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	if (Time < 0.3f || DoneTimer >= 0.0f)
	{
		return FReply::Handled();
	}
	if (Key == EKeys::Escape)
	{
		Finish(false);
		return FReply::Handled();
	}
	OnInput(Key, true, InKeyEvent.IsRepeat());
	return FReply::Handled();
}

FReply UMarsMinigameWidget::NativeOnKeyUp(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	OnInput(InKeyEvent.GetKey(), false, false);
	return FReply::Handled();
}

FReply UMarsMinigameWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (Time >= 0.3f && DoneTimer < 0.0f)
	{
		OnPointer(0, InGeometry.AbsoluteToLocal(InMouseEvent.GetScreenSpacePosition()));
	}
	return FReply::Handled();
}

FReply UMarsMinigameWidget::NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	OnPointer(1, InGeometry.AbsoluteToLocal(InMouseEvent.GetScreenSpacePosition()));
	return FReply::Handled();
}

FReply UMarsMinigameWidget::NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	OnPointer(2, InGeometry.AbsoluteToLocal(InMouseEvent.GetScreenSpacePosition()));
	return FReply::Handled();
}

// ----------------------------------------------------------------------------
// Frame
// ----------------------------------------------------------------------------

FString UMarsMinigameWidget::HelpLine() const
{
	switch (Game)
	{
	case EMarsMinigame::Watering:
		return TEXT("Mouse / A-D: aim the can     hold SPACE / mouse: tilt and pour (steady, not a gush)     R: refill at the tap");
	case EMarsMinigame::Running:
		return TEXT("A / D on the beat, alternating     W / S: belt speed     keep your heart rate in the cardio zone");
	case EMarsMinigame::Synthesis:
		return Syn.Stage == 0 ? TEXT("STEP 1 - RATIO: hold 1 / 2 / 3 (or the valve) to dose each reagent to its line, then SPACE to seal the mix")
			: Syn.Stage == 1 ? TEXT("STEP 2 - REACTOR: A / D heater, W / S vent valve - hold temperature AND pressure in the green")
			: TEXT("STEP 3 - CYCLES: press SPACE as the sweep crosses the green arc (three cycles)");
	case EMarsMinigame::Wiring:
		return TEXT("Drag each wire to the terminal of the same colour   (keys: W/S pick, ENTER, W/S pick, ENTER)");
	case EMarsMinigame::Unpacking:
		return Unp.Stage == 0 ? TEXT("STEP 1 - LATCHES: hold a latch (1-4 or mouse) to release it. Work crosswise: opposite corners in turn")
			: Unp.Stage == 1 ? (Unp.Cut < 1.0f ? TEXT("STEP 2 - SEAL: hold SPACE to run the cutter, W / S to keep the blade depth in the green")
				: TEXT("STEP 2 - SEAL: hold SPACE to peel the thermal seal back"))
			: TEXT("STEP 3 - CORE: hold SPACE to lift it, A / D (or the mouse) to keep the bubble centred. It is warming up");
	case EMarsMinigame::Scanner:
		return Scan.Stage == 0 ? TEXT("STEP 1 - ALIGN: steer the beam crosshair (mouse / WASD) onto the marker and hold it there")
			: Scan.Stage == 1 ? TEXT("STEP 2 - CALIBRATE: A / D frequency, W / S gain - match your trace to the reference and hold it")
			: TEXT("STEP 3 - CONFIRM: each channel settles for a moment - press 1 / 2 / 3 (or click it) while it is green");
	}
	return FString();
}

int32 UMarsMinigameWidget::NativePaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& Out, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace MarsUI;
	const FVector2D Size = Geo.GetLocalSize();
	Box(Out, LayerId, Geo, FVector2D::ZeroVector, Size, FLinearColor(0.0f, 0.0f, 0.0f, 0.55f));
	const FVector2D P = PanelPos(Size);
	LastPanelPos = P;
	const FVector2D PS = PanelSize();
	Box(Out, LayerId + 1, Geo, P, PS, FLinearColor(0.03f, 0.045f, 0.05f, 0.97f));
	Frame(Out, LayerId + 2, Geo, P, PS, Amber * FLinearColor(1, 1, 1, 0.8f), 2.0f);
	Box(Out, LayerId + 2, Geo, P, FVector2D(PS.X, 44.0f), FLinearColor(0.12f, 0.08f, 0.02f, 0.9f));
	Text(Out, LayerId + 3, Geo, Title, P + FVector2D(22, 12), Mono(14, 220), Amber);
	Text(Out, LayerId + 3, Geo, TEXT("ESC  CANCEL"), P + FVector2D(PS.X - 130.0f, 16), Mono(8, 160), AmberDim * 1.6f);
	Text(Out, LayerId + 3, Geo, HelpLine(), P + FVector2D(22, 54), Mono(8, 120), AmberDim * 1.8f);

	switch (Game)
	{
	case EMarsMinigame::Watering:  PaintWatering(Out, LayerId + 3, Geo, P); break;
	case EMarsMinigame::Running:   PaintRunning(Out, LayerId + 3, Geo, P); break;
	case EMarsMinigame::Synthesis: PaintSynthesis(Out, LayerId + 3, Geo, P); break;
	case EMarsMinigame::Wiring:    PaintWiring(Out, LayerId + 3, Geo, P); break;
	case EMarsMinigame::Unpacking: PaintUnpacking(Out, LayerId + 3, Geo, P); break;
	case EMarsMinigame::Scanner:   PaintScanner(Out, LayerId + 3, Geo, P); break;
	}

	if (FeedbackTime > 0.0f)
	{
		TextCentered(Out, LayerId + 19, Geo, Feedback, FVector2D(P.X + PS.X * 0.5f, P.Y + PS.Y - 30.0f), Mono(10, 160), FLinearColor(1.0f, 0.4f, 0.25f, FMath::Min(FeedbackTime, 1.0f)));
	}
	if (DoneTimer >= 0.0f)
	{
		Box(Out, LayerId + 20, Geo, P + FVector2D(0, PS.Y * 0.4f), FVector2D(PS.X, 70.0f), FLinearColor(0.02f, 0.2f, 0.06f, 0.92f));
		TextCentered(Out, LayerId + 21, Geo, TEXT("TASK COMPLETE"), FVector2D(P.X + PS.X * 0.5f, P.Y + PS.Y * 0.4f + 18.0f), Mono(22, 300), Phosphor);
	}
	return LayerId + 22;
}

// ----------------------------------------------------------------------------
// Wiring
// ----------------------------------------------------------------------------

void UMarsMinigameWidget::TickWiring(float Dt)
{
	if (bAutoPlay)
	{
		AutoTimer -= Dt;
		if (AutoTimer <= 0.0f)
		{
			AutoTimer = 0.45f;
			for (int32 i = 0; i < 4; ++i)
			{
				if (!Wire.bWired[i])
				{
					Wire.bWired[i] = true;
					Beep(1.3f);
					break;
				}
			}
		}
	}
	if (Wire.bWired[0] && Wire.bWired[1] && Wire.bWired[2] && Wire.bWired[3])
	{
		Finish(true);
	}
}

void UMarsMinigameWidget::InputWiring(const FKey& Key, bool bDown, bool bRepeat)
{
	if (!bDown || bRepeat)
	{
		return;
	}
	if (Key == EKeys::W || Key == EKeys::Up)
	{
		if (Wire.KeySelRight >= 0) { Wire.KeySelRight = (Wire.KeySelRight + 3) % 4; } else { Wire.KeySelLeft = (Wire.KeySelLeft + 3) % 4; }
		Beep(1.0f);
	}
	if (Key == EKeys::S || Key == EKeys::Down)
	{
		if (Wire.KeySelRight >= 0) { Wire.KeySelRight = (Wire.KeySelRight + 1) % 4; } else { Wire.KeySelLeft = (Wire.KeySelLeft + 1) % 4; }
		Beep(1.0f);
	}
	if (Key == EKeys::Enter || Key == EKeys::SpaceBar || Key == EKeys::E)
	{
		if (Wire.KeySelRight < 0)
		{
			if (!Wire.bWired[Wire.KeySelLeft])
			{
				Wire.KeySelRight = 0;
				Beep(1.2f);
			}
		}
		else
		{
			if (Wire.RightOrder[Wire.KeySelRight] == Wire.KeySelLeft)
			{
				Wire.bWired[Wire.KeySelLeft] = true;
				Beep(1.5f);
			}
			else
			{
				Say(TEXT("WRONG TERMINAL - sparks. Match the colours"), 1.5f);
				Beep(0.45f);
			}
			Wire.KeySelRight = -1;
		}
	}
}

FVector2D UMarsMinigameWidget::WireLeft(const FVector2D& P, int32 i) const
{
	return P + FVector2D(120.0f, 130.0f + i * 70.0f);
}

FVector2D UMarsMinigameWidget::WireRight(const FVector2D& P, int32 i) const
{
	return P + FVector2D(PanelSize().X - 120.0f, 130.0f + i * 70.0f);
}

void UMarsMinigameWidget::PointerWiring(int32 Event, const FVector2D& Local)
{
	const FVector2D P = LastPanelPos;
	if (Event == 0)
	{
		for (int32 i = 0; i < 4; ++i)
		{
			if (!Wire.bWired[i] && FVector2D::Distance(Local, WireLeft(P, i)) < 34.0f)
			{
				Wire.Dragging = i;
				Beep(1.1f);
			}
		}
	}
	else if (Event == 1 && Wire.Dragging >= 0)
	{
		for (int32 j = 0; j < 4; ++j)
		{
			if (FVector2D::Distance(Local, WireRight(P, j)) < 38.0f)
			{
				if (Wire.RightOrder[j] == Wire.Dragging)
				{
					Wire.bWired[Wire.Dragging] = true;
					Beep(1.5f);
				}
				else
				{
					Say(TEXT("WRONG TERMINAL - sparks. Match the colours"), 1.5f);
					Beep(0.45f);
				}
			}
		}
		Wire.Dragging = -1;
	}
}

void UMarsMinigameWidget::PaintWiring(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, const FVector2D& P) const
{
	using namespace MarsUI;
	Box(Out, Layer, Geo, P + FVector2D(60.0f, 96.0f), FVector2D(PanelSize().X - 120.0f, 300.0f), FLinearColor(0.06f, 0.065f, 0.07f));
	for (int32 i = 0; i < 4; ++i)
	{
		const FVector2D L = WireLeft(P, i);
		const FVector2D Rt = WireRight(P, i);
		Box(Out, Layer + 1, Geo, L - FVector2D(60.0f, 10.0f), FVector2D(60.0f, 20.0f), MgWireColors[i] * 0.7f);
		Box(Out, Layer + 2, Geo, L - FVector2D(10.0f, 12.0f), FVector2D(20.0f, 24.0f), MgWireColors[i]);
		const FLinearColor RC = MgWireColors[Wire.RightOrder[i]];
		Box(Out, Layer + 1, Geo, Rt, FVector2D(60.0f, 20.0f), RC * 0.7f);
		Box(Out, Layer + 2, Geo, Rt - FVector2D(10.0f, 12.0f), FVector2D(20.0f, 24.0f), RC);
		if (Wire.KeySelRight < 0 && i == Wire.KeySelLeft && !Wire.bWired[i])
		{
			Frame(Out, Layer + 3, Geo, L - FVector2D(16.0f, 18.0f), FVector2D(32.0f, 36.0f), FLinearColor::White, 2.0f);
		}
		if (Wire.KeySelRight == i)
		{
			Frame(Out, Layer + 3, Geo, Rt - FVector2D(16.0f, 18.0f), FVector2D(32.0f, 36.0f), FLinearColor::White, 2.0f);
		}
	}
	for (int32 i = 0; i < 4; ++i)
	{
		if (!Wire.bWired[i])
		{
			continue;
		}
		int32 j = 0;
		for (; j < 4 && Wire.RightOrder[j] != i; ++j) {}
		Bar(Out, Layer + 4, Geo, WireLeft(P, i), WireRight(P, FMath::Min(j, 3)), MgWireColors[i], 9.0f);
	}
	if (Wire.Dragging >= 0)
	{
		Bar(Out, Layer + 4, Geo, WireLeft(P, Wire.Dragging), Mouse, MgWireColors[Wire.Dragging], 9.0f);
	}
	int32 Done = 0;
	for (bool b : Wire.bWired)
	{
		Done += b ? 1 : 0;
	}
	Text(Out, Layer, Geo, FString::Printf(TEXT("CIRCUITS  %d / 4"), Done), P + FVector2D(60.0f, 405.0f), Mono(11, 160), Done == 4 ? Phosphor : Amber);
}
