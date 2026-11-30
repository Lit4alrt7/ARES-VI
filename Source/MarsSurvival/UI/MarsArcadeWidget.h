#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "MarsArcadeWidget.generated.h"

DECLARE_MULTICAST_DELEGATE(FOnMarsArcadeClosed);

/**
 * Crew Quarters rec console (full-screen while in use; the station clock keeps running).
 *   MENU  : 1 REGOLITH RUN   2 MAIL FROM EARTH   3 LOG OFF          (W/S + ENTER, or the number keys)
 *   GAME  : REGOLITH RUN - steer the survey rover up an endless canyon (A/D or arrows), dodge boulders,
 *           scoop ice crystals, outrun dust devils. Three hull plates. Speed climbs with distance.
 *   MAIL  : personal messages that came up on the last supply drop (A/D to turn pages)
 *   ESC   : back / log off
 */
UCLASS()
class MARSSURVIVAL_API UMarsArcadeWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	FOnMarsArcadeClosed OnClosed;

	/** Dev capture: jump straight into a run with an autopilot that weaves between rocks. */
	void DevStartRun() { StartGame(); bAutoPilot = true; }

protected:
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnKeyUp(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

private:
	enum class EScreen : uint8 { Menu, Game, GameOver, Mail };

	struct FEntity
	{
		FVector2D Pos;      // playfield units: X 0..1 across, Y 0..1 down (1 = bottom)
		float Radius = 0.04f;
		uint8 Kind = 0;     // 0 boulder, 1 ice crystal, 2 dust devil
		float Phase = 0.0f;
	};

	void StartGame();
	void TickGame(float Dt);
	void EndGame();
	void Select(int32 Index);
	void Beep(float Pitch) const;

	void PaintMenu(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo) const;
	void PaintGame(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo) const;
	void PaintMail(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo) const;

	EScreen Screen = EScreen::Menu;
	int32 MenuIndex = 0;
	int32 MailPage = 0;
	float Time = 0.0f;

	// Game state
	FRandomStream Rng;
	TArray<FEntity> Entities;
	float RoverX = 0.5f;
	float Speed = 0.32f;        // playfield heights per second
	float Distance = 0.0f;
	float Spawn = 0.0f;
	float Invuln = 0.0f;
	float Shake = 0.0f;
	int32 Hull = 3;
	int32 Ice = 0;
	int32 Score = 0;
	int32 HighScore = 0;
	bool bNewHigh = false;
	bool bLeft = false;
	bool bRight = false;
	bool bAutoPilot = false;
	float Scroll = 0.0f;
};
