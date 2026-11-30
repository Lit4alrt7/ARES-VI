#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Styling/SlateBrush.h"
#include "MarsCctvWidget.generated.h"

class AMarsCctvBank;

DECLARE_MULTICAST_DELEGATE(FOnMarsCctvClosed);

/**
 * Full-screen security monitor (Command CCTV console). One camera at a time on a CRT: scanlines, a rolling
 * hum bar, vignette, REC lamp, timestamp, and static that tears the picture every time you switch. A camera
 * map in the corner (click or 1-6 / A-D) and ESC to leave. When you are sick enough, switching can put the
 * creature right in front of the lens - or let it dart across the frame in the static. The station keeps
 * running while you watch.
 */
UCLASS()
class MARSSURVIVAL_API UMarsCctvWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	FOnMarsCctvClosed OnClosed;

	void SetBank(AMarsCctvBank* InBank);

	/** Dev capture: switch to a camera as if the player had. */
	void DevSelect(int32 FeedIndex) { Select(FeedIndex); }

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

private:
	void Select(int32 FeedIndex);
	void Sound(int32 Kind) const;
	/** Camera-map button rectangles (local space) for the current geometry. */
	void ButtonRects(const FVector2D& Size, TArray<FSlateRect>& Out) const;

	TWeakObjectPtr<AMarsCctvBank> Bank;
	int32 Feed = 0;
	float Time = 0.0f;
	float SwitchFlash = 0.0f;      // full static after a switch
	float DartTime = -1.0f;        // >= 0 while the thing crosses the frame
	float DartDir = 1.0f;
	mutable FSlateBrush FeedBrush;
};
