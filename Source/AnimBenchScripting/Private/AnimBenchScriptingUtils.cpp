// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#include "AnimBenchScriptingUtils.h"
#include "AnimBenchLog.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"

namespace AnimBenchScripting
{
	bool IsExportNotifyTrack(const TCHAR* Function, const FName TrackName)
	{
		if (TrackName != ExportNotifyTrack)
		{
			return false;
		}

		UE_LOG(LogAnimBench, Warning, TEXT("%s: the '%s' notify track belongs to AnimBench's Export, which replaces it on every export. Use another track name."),
			Function, *ExportNotifyTrack.ToString());
		return true;
	}

	bool CheckNewAssetPath(const TCHAR* Function, const FString& PackagePath, const FString& AssetName, FString& OutPackageName)
	{
		if (AssetName.IsEmpty() || PackagePath.IsEmpty())
		{
			UE_LOG(LogAnimBench, Warning, TEXT("%s: needs a folder and an asset name."), Function);
			return false;
		}

		OutPackageName = PackagePath / AssetName;
		FText Reason;
		if (!FPackageName::IsValidLongPackageName(OutPackageName, /*bIncludeReadOnlyRoots*/ false, &Reason))
		{
			UE_LOG(LogAnimBench, Warning, TEXT("%s: '%s' is not a valid asset path: %s"), Function, *OutPackageName, *Reason.ToString());
			return false;
		}

		if (FindPackage(nullptr, *OutPackageName) || FPackageName::DoesPackageExist(OutPackageName))
		{
			UE_LOG(LogAnimBench, Warning, TEXT("%s: '%s' already exists."), Function, *OutPackageName);
			return false;
		}

		return true;
	}
}
