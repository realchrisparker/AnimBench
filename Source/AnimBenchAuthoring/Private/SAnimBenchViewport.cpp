// AnimBench - Copyright (c) 2026 Job Studios. License: to be decided before the first release.

#include "SAnimBenchViewport.h"

#include "AnimBenchPreviewScene.h"
#include "AnimBenchViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "PreviewProfileController.h"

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
