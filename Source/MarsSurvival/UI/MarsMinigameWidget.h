#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "MarsMinigameWidget.generated.h"

class AMarsWateringCan;

/** The hands-on tasks behind daily routines, lab work and repairs. */
UENUM(BlueprintType)
enum class EMarsMinigame : uint8
{
	/** WateringMinigame: aim the watering can over four flower pots, tilt it for a steady stream, hit the moisture band. */
	Watering,
	/** RunningMinigame: stride on the beat (A / D), set the belt speed (W / S), hold your heart rate in the cardio zone. */
	Running,
	/** SynthesisMinigame: dose three reagents to the recipe ratio, balance reactor temperature and pressure, time three synthesis cycles. */
	Synthesis,
	/** Electrical repair: connect each wire to the terminal of the same colour. */
	Wiring,
	/** UnpackingMinigame: release the crate's pressure latches crosswise, cut and peel the thermal seal, lift the cold core out level. */
	Unpacking,
	/** ScannerMinigame: align the biometric beams on head, chest and abdomen, calibrate the sensor frequency, confirm each reading. */
	Scanner
};

DECLARE_MULTICAST_DELEGATE_OneParam(FOnMarsMinigameFinished, bool /*bSuccess*/);

/**
 * The routine-task panel (UMarsRoutineMinigameSystem in the design notes): one widget, six tactile tasks.
 * Opened by a station, it takes the keyboard and mouse until you finish (success) or press ESC (cancel).
 * Every task is forgiving - a mistake costs time, never the story - and the station keeps running.
 * Implementation is split by family: MarsMinigameWidget.cpp (shell + wiring), MarsMinigameRoutine.cpp
 * (watering, running), MarsMinigameLab.cpp (synthesis, unpacking, scanner).
 */
UCLASS()
class MARSSURVIVAL_API UMarsMinigameWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	FOnMarsMinigameFinished OnFinished;

	void Setup(EMarsMinigame InGame, const FString& InTitle);

	/** Dev capture: let the task play itself. */
	void SetAutoPlay(bool bOn) { bAutoPlay = bOn; }

	/** The watering can in your hands during the watering task (tilts with the pour). */
	void SetHeldCan(AMarsWateringCan* Can);

	EMarsMinigame GetGame() const { return Game; }

protected:
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnKeyUp(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

private:
	// ---- Shell ----
	void Beep(float Pitch) const;
	void Finish(bool bSuccess);
	void Say(const FString& Text, float Seconds = 1.6f);
	FVector2D PanelPos(const FVector2D& Size) const;
	FVector2D PanelSize() const { return FVector2D(760.0f, 470.0f); }
	FString HelpLine() const;
	static void Lines(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, const TArray<FVector2f>& Pts, const FLinearColor& Col, float Thickness);
	/** A thick segment: Slate draws it as a rotated rectangle (used for petals, leaves, the can's body). */
	static void Bar(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, const FVector2D& A, const FVector2D& B, const FLinearColor& Col, float Thickness);
	/** Input as "held" flags + presses, so every task can use keys and mouse the same way. */
	void OnInput(const FKey& Key, bool bDown, bool bRepeat);
	void OnPointer(int32 Event, const FVector2D& Local);   // 0 down, 1 up, 2 move

	// ---- Watering ----
	void TickWatering(float Dt);
	void InputWatering(const FKey& Key, bool bDown, bool bRepeat);
	void PointerWatering(int32 Event, const FVector2D& Local);
	void PaintWatering(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, const FVector2D& P) const;
	FVector2D CanPivot(const FVector2D& P) const;
	FVector2D RosePoint(const FVector2D& P) const;
	FVector2D RoseDir() const;
	float StreamLandingX(const FVector2D& P, float SoilY) const;

	// ---- Running ----
	void TickRunning(float Dt);
	void InputRunning(const FKey& Key, bool bDown, bool bRepeat);
	void PaintRunning(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, const FVector2D& P) const;
	void Stride(bool bLeftFoot);
	float BeatInterval() const;

	// ---- Synthesis ----
	void TickSynthesis(float Dt);
	void InputSynthesis(const FKey& Key, bool bDown, bool bRepeat);
	void PointerSynthesis(int32 Event, const FVector2D& Local);
	void PaintSynthesis(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, const FVector2D& P) const;
	void SynthesisCycleHit();

	// ---- Wiring ----
	void TickWiring(float Dt);
	void InputWiring(const FKey& Key, bool bDown, bool bRepeat);
	void PointerWiring(int32 Event, const FVector2D& Local);
	void PaintWiring(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, const FVector2D& P) const;
	FVector2D WireLeft(const FVector2D& P, int32 i) const;
	FVector2D WireRight(const FVector2D& P, int32 i) const;

	// ---- Unpacking ----
	void TickUnpacking(float Dt);
	void InputUnpacking(const FKey& Key, bool bDown, bool bRepeat);
	void PointerUnpacking(int32 Event, const FVector2D& Local);
	void PaintUnpacking(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, const FVector2D& P) const;
	FVector2D LatchPos(const FVector2D& P, int32 i) const;
	FVector2D SealPoint(const FVector2D& P, float U) const;

	// ---- Scanner ----
	void TickScanner(float Dt);
	void InputScanner(const FKey& Key, bool bDown, bool bRepeat);
	void PointerScanner(int32 Event, const FVector2D& Local);
	void PaintScanner(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, const FVector2D& P) const;
	FVector2D ScanTarget(const FVector2D& P) const;
	void ConfirmReading(int32 Channel);

	// ---- Common state ----
	EMarsMinigame Game = EMarsMinigame::Watering;
	FString Title;
	float Time = 0.0f;
	float DoneTimer = -1.0f;      // >= 0: task complete, closing
	bool bAutoPlay = false;
	FString Feedback;
	float FeedbackTime = 0.0f;
	FVector2D Mouse = FVector2D::ZeroVector;
	bool bMouseDown = false;
	bool bAction = false;         // SPACE / E / mouse held
	int32 AxisX = 0;              // A / D (or arrows) held: -1, 0, 1
	int32 AxisY = 0;              // W / S held: +1 up, -1 down
	int32 HeldNumber = -1;        // 1..4 held (index 0..3), or -1
	mutable FVector2D LastPanelPos = FVector2D::ZeroVector;
	float AutoTimer = 0.0f;

	TWeakObjectPtr<AMarsWateringCan> HeldCan;

	struct FWatering
	{
		float CanX = 0.12f;           // 0..1 across the planter
		float Tilt = 0.0f;            // degrees, 0 level .. 75 tipped
		float Water = 1.0f;           // can level
		float Refill = -1.0f;         // >= 0: refilling at the tap
		float Moisture[4] = { 0.22f, 0.36f, 0.16f, 0.3f };
		float Settled[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
		float Flooded[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
		float SteadyTime = 0.0f;
		float LandX = -1.0f;          // where the stream lands (panel x), or -1
		bool bMouseAim = false;
	} Wat;

	struct FRunning
	{
		float BeatAcc = 0.0f;         // accumulated beats
		float Speed = 6.0f;           // km/h
		float HeartRate = 92.0f;
		float Conditioning = 0.0f;
		float Stamina = 1.0f;
		float Distance = 0.0f;        // metres
		int32 GoodSteps = 0;
		bool bNextLeft = true;
		float LastHit = 0.0f;
		float HrHistory[64] = {};
		int32 HrHead = 0;
		float HrSample = 0.0f;
		int32 LastAutoBeat = -1;
	} Run;

	struct FSynthesis
	{
		int32 Stage = 0;              // 0 ratios, 1 reactor, 2 cycles
		float Fill[3] = { 0.0f, 0.0f, 0.0f };
		float Target[3] = { 0.75f, 0.5f, 0.25f };
		float SealTimer = 0.0f;
		float Temp = 22.0f;           // C
		float Pressure = 101.0f;      // kPa
		float Heater = 0.25f;
		float Vent = 0.2f;
		float Exotherm = 0.0f;
		float NextExotherm = 5.0f;
		float Stability = 0.0f;
		float Sweep = 0.0f;           // degrees
		float ArcStart = 60.0f;
		float ArcWidth = 60.0f;
		int32 Cycles = 0;
	} Syn;

	struct FWiring
	{
		int32 RightOrder[4] = { 2, 0, 3, 1 };
		bool bWired[4] = { false, false, false, false };
		int32 Dragging = -1;
		int32 KeySelLeft = 0;
		int32 KeySelRight = -1;
	} Wire;

	struct FUnpacking
	{
		int32 Stage = 0;              // 0 latches, 1 cut + peel, 2 lift
		bool bReleased[4] = { false, false, false, false };
		int32 ReleaseCount = 0;
		int32 LastReleased = -1;
		int32 Holding = -1;
		float HoldTime = 0.0f;
		float Pressure = 1.0f;        // bar over ambient
		float Cut = 0.0f;             // 0..1 around the seal
		float Depth = 0.5f;
		float DepthVel = 0.0f;
		float Peel = 0.0f;
		float Bubble = 0.0f;          // -1..1
		float BubbleVel = 0.0f;
		float Lift = 0.0f;
		float CoreTemp = -78.0f;
	} Unp;

	struct FScanner
	{
		int32 Stage = 0;              // 0 align (3 targets), 1 calibrate, 2 confirm
		int32 TargetIndex = 0;
		FVector2D Reticle = FVector2D(0.0f, 0.0f);   // panel-relative
		bool bReticleInit = false;
		float Align = 0.0f;
		float Freq = 0.15f;
		float TargetFreq = 0.6f;
		float Gain = 0.25f;
		float TargetGain = 0.7f;
		float Lock = 0.0f;
		float SettleIn[3] = { 1.2f, 2.0f, 2.8f };    // seconds until each channel settles
		float SettleFor[3] = { 0.0f, 0.0f, 0.0f };   // > 0: settled right now
		bool bConfirmed[3] = { false, false, false };
		FString Readout[3];
	} Scan;
};
