#include "DebugMenu.h"

#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace DebugMenuData
{
	struct FTuningRow
	{
		const TCHAR* Name;
		double RiderSim::Tuning::* Member;
		double Step;
		double Min;
		double Max;
	};

	const FTuningRow TuningRows[] = {
		{TEXT("Tuck push"), &RiderSim::Tuning::TuckAccel, 0.5, 0.0, 15.0},
		{TEXT("Tuck drag"), &RiderSim::Tuning::TuckDrag, 0.0001, 0.0005, 0.01},
		{TEXT("Tuck turn"), &RiderSim::Tuning::TuckTurn, 0.05, 0.1, 1.0},
		{TEXT("Boost push"), &RiderSim::Tuning::BoostAccel, 0.5, 0.0, 25.0},
		{TEXT("Normal drag"), &RiderSim::Tuning::Drag, 0.0002, 0.0005, 0.01},
		{TEXT("Turn speed"), &RiderSim::Tuning::TurnFast, 5.0, 10.0, 180.0},
		{TEXT("Grip"), &RiderSim::Tuning::Grip, 0.5, 0.5, 20.0},
		{TEXT("Air steering"), &RiderSim::Tuning::AirTurn, 2.0, 0.0, 60.0},
		{TEXT("Jump power"), &RiderSim::Tuning::JumpMax, 0.5, 4.0, 30.0},
		{TEXT("Gravity up"), &RiderSim::Tuning::GravityUp, 1.0, 5.0, 60.0},
		{TEXT("Gravity down"), &RiderSim::Tuning::GravityDown, 1.0, 5.0, 60.0},
		{TEXT("Spin speed"), &RiderSim::Tuning::SpinRate, 25.0, 100.0, 1500.0},
		{TEXT("Trick charge"), &RiderSim::Tuning::WindBoost, 0.1, 1.0, 4.0},
		{TEXT("Landing help"), &RiderSim::Tuning::LandAssist, 1.0, 0.0, 20.0},
		{TEXT("Rail help"), &RiderSim::Tuning::RailHelp, 0.2, 0.2, 6.0},
	};

	FString TuningFile()
	{
		return FPaths::ProjectSavedDir() / TEXT("DebugTuning.txt");
	}

	FString FormatTuning(const FTuningRow& Row, double Value)
	{
		return Row.Step < 0.01 ? FString::Printf(TEXT("%.4f"), Value) : FString::Printf(TEXT("%.2f"), Value);
	}
}

using namespace DebugMenuData;

void FDebugMenu::Add(const FString& Label, TFunction<FString()> Value, TFunction<void(int32)> Change)
{
	Items.Add({Label, MoveTemp(Value), MoveTemp(Change)});
}

void FDebugMenu::AddTuning(RiderSim::Tuning& Tuning)
{
	RiderSim::Tuning* Target = &Tuning;
	for (const FTuningRow& Row : TuningRows)
	{
		const FTuningRow* Data = &Row;
		Add(Data->Name,
			[Data, Target]
			{
				const double Now = Target->*(Data->Member);
				const double Normal = RiderSim::Tuning().*(Data->Member);
				return FormatTuning(*Data, Now) + (FMath::IsNearlyEqual(Now, Normal, Data->Step * 0.01) ? TEXT("") : TEXT("  *"));
			},
			[Data, Target](int32 Direction)
			{
				double& Now = Target->*(Data->Member);
				Now = FMath::Clamp(Now + Direction * Data->Step, Data->Min, Data->Max);
			});
	}
}

bool FDebugMenu::Update(const APlayerController& Controller, float DeltaSeconds)
{
	const auto Pressed = [&Controller](const FKey& A, const FKey& B)
	{
		return Controller.WasInputKeyJustPressed(A) || Controller.WasInputKeyJustPressed(B);
	};
	const auto Down = [&Controller](const FKey& A, const FKey& B)
	{
		return Controller.IsInputKeyDown(A) || Controller.IsInputKeyDown(B);
	};

	if (Pressed(EKeys::M, EKeys::Gamepad_Special_Left))
	{
		bOpen = !bOpen;
		return true;
	}
	if (!bOpen || Items.IsEmpty())
	{
		return false;
	}
	if (Pressed(EKeys::Escape, EKeys::Gamepad_FaceButton_Right))
	{
		bOpen = false;
		return true;
	}

	const int32 Move = (Down(EKeys::Down, EKeys::Gamepad_DPad_Down) ? 1 : 0) - (Down(EKeys::Up, EKeys::Gamepad_DPad_Up) ? 1 : 0);
	const int32 Change = (Down(EKeys::Right, EKeys::Gamepad_DPad_Right) ? 1 : 0) - (Down(EKeys::Left, EKeys::Gamepad_DPad_Left) ? 1 : 0);
	const bool bFirst = Pressed(EKeys::Down, EKeys::Gamepad_DPad_Down) || Pressed(EKeys::Up, EKeys::Gamepad_DPad_Up)
		|| Pressed(EKeys::Right, EKeys::Gamepad_DPad_Right) || Pressed(EKeys::Left, EKeys::Gamepad_DPad_Left);
	RepeatLeft -= DeltaSeconds;
	if (bFirst || ((Move != 0 || Change != 0) && RepeatLeft <= 0.0f))
	{
		RepeatLeft = bFirst ? 0.35f : 0.08f; // Hold a key to repeat.
		Selected = (Selected + Move + Items.Num()) % Items.Num();
		// TuningRows without a value are actions. Only Enter and Cross start them.
		if (Change != 0 && Items[Selected].Value)
		{
			Items[Selected].Change(Change);
		}
	}
	if (Pressed(EKeys::Enter, EKeys::Gamepad_FaceButton_Bottom))
	{
		// Copy first: an action can change the menu.
		const TFunction<void(int32)> Action = Items[Selected].Change;
		Action(1);
	}
	return true;
}

bool FDebugMenu::Save(const RiderSim::Tuning& Tuning)
{
	FString Text;
	for (const FTuningRow& Row : TuningRows)
	{
		Text += FString::Printf(TEXT("%s=%f\n"), Row.Name, Tuning.*(Row.Member));
	}
	return FFileHelper::SaveStringToFile(Text, *TuningFile());
}

void FDebugMenu::Load(RiderSim::Tuning& Tuning)
{
	TArray<FString> Lines;
	if (!FPaths::FileExists(TuningFile()) || !FFileHelper::LoadFileToStringArray(Lines, *TuningFile()))
	{
		return;
	}
	for (const FString& Line : Lines)
	{
		FString Name, Value;
		if (!Line.Split(TEXT("="), &Name, &Value) || !Value.IsNumeric())
		{
			continue;
		}
		for (const FTuningRow& Row : TuningRows)
		{
			if (Name == Row.Name)
			{
				Tuning.*(Row.Member) = FMath::Clamp(FCString::Atod(*Value), Row.Min, Row.Max);
			}
		}
	}
}
