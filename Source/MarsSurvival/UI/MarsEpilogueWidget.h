#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Core/MarsLore.h"
#include "MarsEpilogueWidget.generated.h"

DECLARE_MULTICAST_DELEGATE(FOnMarsEpilogueFinished);

/**
 * After the Sol 12 transmission: what happened next, page by page over a slow star field
 * (teletype text, ENTER / SPACE for the next page, ESC to skip). The pages come from MarsLore and
 * change with the player's choices. A.R.I.A. reads its own final log entry aloud.
 */
UCLASS()
class MARSSURVIVAL_API UMarsEpilogueWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	FOnMarsEpilogueFinished OnFinished;

	/** Dev capture: jump to a page. */
	void DevShowPage(int32 Page) { GoToPage(Page); PageTime = 100.0f; }

protected:
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

private:
	void Advance();
	void GoToPage(int32 Page);
	void Beep(float Pitch) const;

	TArray<FMarsEpiloguePage> Pages;
	int32 PageIndex = 0;
	float PageTime = 0.0f;
	float Time = 0.0f;
	int32 LastTickChar = 0;
	bool bDone = false;
};
