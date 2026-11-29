// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#pragma once

#include "CoreMinimal.h"

/** Checks shared by the scripting libraries. */
namespace AnimBenchScripting
{
	/**
	 * The notify track AnimBench's Export writes. Export replaces everything on it, so the scripting functions refuse to write there:
	 * what they added would be lost on the next export.
	 */
	inline const FName ExportNotifyTrack(TEXT("AnimBench"));

	/** True, with a log line naming Function, when TrackName is the track Export owns. */
	bool IsExportNotifyTrack(const TCHAR* Function, FName TrackName);

	/**
	 * Checks that PackagePath / AssetName is a valid place for a new asset: a valid long package name under a writable root, with
	 * nothing loaded or saved there yet. Logs why when it is not.
	 */
	bool CheckNewAssetPath(const TCHAR* Function, const FString& PackagePath, const FString& AssetName, FString& OutPackageName);
}
