#pragma once

#include "CoreMinimal.h"
#include "RiderSim.h"

class APlayerController;

/** A list of test options. The pawn owns it and SlopeHUD draws it. M or Create / Select opens it. */
class FDebugMenu
{
public:
	struct FItem
	{
		FString Label;
		TFunction<FString()> Value;       // Can be empty.
		TFunction<void(int32)> Change;    // -1 or 1. Enter and Cross send 1.
	};

	void Add(const FString& Label, TFunction<FString()> Value, TFunction<void(int32)> Change);

	/** Adds one row for each feel value. */
	void AddTuning(RiderSim::Tuning& Tuning);

	/** Reads the keys. Returns true while the menu is open. */
	bool Update(const APlayerController& Controller, float DeltaSeconds);

	bool IsOpen() const { return bOpen; }
	void Close() { bOpen = false; }
	int32 GetSelected() const { return Selected; }
	const TArray<FItem>& GetItems() const { return Items; }

	/** Saved/DebugTuning.txt keeps the feel values between sessions. */
	static bool Save(const RiderSim::Tuning& Tuning);
	static void Load(RiderSim::Tuning& Tuning);

private:
	TArray<FItem> Items;
	int32 Selected = 0;
	bool bOpen = false;
	float RepeatLeft = 0.0f;
};
