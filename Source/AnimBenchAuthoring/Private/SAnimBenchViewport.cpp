// AnimBench - Copyright (c) 2026 Job Studios. All rights reserved.

#include "SAnimBenchViewport.h"

#include "AnimBenchPreviewScene.h"
#include "AnimBenchViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "PreviewProfileController.h"
#include "Styling/AppStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

void SAnimBenchViewportToolbar::Construct(const FArguments& InArgs, TSharedPtr<ICommonEditorViewportToolbarInfoProvider> InInfoProvider)
{
	SCommonEditorViewportToolbarBase::Construct(
		SCommonEditorViewportToolbarBase::FArguments()
			.AddRealtimeButton(false)
			.PreviewProfileController(MakeShared<FPreviewProfileController>()),
		InInfoProvider);
}

void SAnimBenchViewport::Construct(const FArguments& InArgs)
{
	ModeTools = InArgs._ModeTools;
	PreviewScene = InArgs._PreviewScene;
	Message = InArgs._Message;

	SEditorViewport::Construct(SEditorViewport::FArguments().IsEnabled(FSlateApplication::Get().GetNormalExecutionAttribute()));
}

TSharedRef<FEditorViewportClient> SAnimBenchViewport::MakeEditorViewportClient()
{
	ViewportClient = MakeShared<FAnimBenchViewportClient>(ModeTools, *PreviewScene.Pin(), SharedThis(this));
	return ViewportClient.ToSharedRef();
}

TSharedPtr<SWidget> SAnimBenchViewport::BuildViewportToolbar()
{
	return SNew(SAnimBenchViewportToolbar, SharedThis(this));
}

void SAnimBenchViewport::PopulateViewportOverlays(TSharedRef<SOverlay> Overlay)
{
	SEditorViewport::PopulateViewportOverlays(Overlay);

	Overlay->AddSlot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush("FloatingBorder"))
			.Padding(FMargin(16.0f, 10.0f))
			.Visibility_Lambda([this]() { return Message.Get().IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible; })
			[
				SNew(STextBlock)
				.Text_Lambda([this]() { return Message.Get(); })
				.Justification(ETextJustify::Center)
				.AutoWrapText(true)
			]
		];
}

TSharedRef<SEditorViewport> SAnimBenchViewport::GetViewportWidget()
{
	return SharedThis(this);
}

TSharedPtr<FExtender> SAnimBenchViewport::GetExtenders() const
{
	return MakeShared<FExtender>();
}

void SAnimBenchViewport::OnFloatingButtonClicked()
{
}
