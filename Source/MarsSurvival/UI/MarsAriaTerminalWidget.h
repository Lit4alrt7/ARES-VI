#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "MarsAriaTerminalWidget.generated.h"

DECLARE_MULTICAST_DELEGATE(FOnMarsAriaTerminalClosed);

/**
 * Crew <-> A.R.I.A. terminal (T). A comm panel on the right of the screen while the station keeps
 * running: type anything, ENTER to send, and A.R.I.A. answers on screen and out loud.
 *   ENTER send   ESC close   UP recall last line   TAB cycle suggested questions   PGUP/PGDN scroll
 *   F1 / F2 / F3 (or click) quick replies: STATION (operations), ARCHIVE (spaceflight history),
 *   PLAYFUL (flirt and banter) - each chip offers a fresh line after you use it.
 * "humour 40%" or "set honesty to 100" changes A.R.I.A.'s personality settings on the spot.
 */
UCLASS()
class MARSSURVIVAL_API UMarsAriaTerminalWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	FOnMarsAriaTerminalClosed OnClosed;

	/** Dev capture: type and send a line as if the player had. */
	void DevSend(const FString& Text);

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnKeyChar(const FGeometry& InGeometry, const FCharacterEvent& InCharacterEvent) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

public:
	/** Quick reply: 0 station, 1 archive, 2 playful. Sends the chip's current line. */
	void SendChoice(int32 Category);

private:
	void Send();
	void Beep(float Pitch) const;
	float GetVoiceLevel() const;
	FString ChoiceLine(int32 Category) const;

	int32 ChoiceIndex[3] = { 0, 0, 0 };
	mutable FVector2D ChipPos[3];
	mutable FVector2D ChipSize = FVector2D::ZeroVector;

	FString Input;
	FString LastSent;
	int32 SuggestionIndex = -1;
	int32 ScrollLines = 0;
	float Time = 0.0f;
	int32 SeenLines = 0;
};
