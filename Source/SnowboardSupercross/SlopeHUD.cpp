#include "SlopeHUD.h"

#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "SnowRiderPawn.h"

void ASlopeHUD::DrawHUD()
{
	Super::DrawHUD();
	const ASnowRiderPawn* Pawn = Cast<ASnowRiderPawn>(GetOwningPawn());
	if (!Pawn || !Canvas)
	{
		return;
	}
	const RiderSim::Rider& R = Pawn->GetRider();

	float Y = 30.0f;
	const auto Line = [this, &Y](const FString& Text, const FLinearColor& Color = FLinearColor::Black)
	{
		DrawText(Text, Color, 30.0f, Y, GEngine->GetMediumFont(), 1.6f);
		Y += 28.0f;
	};
	Line(FString(ANSI_TO_TCHAR(RiderSim::Slope::Active().Name)));
	Line(FString::Printf(TEXT("%.0f km/h"), R.SpeedKmh()));
	Line(FString::Printf(TEXT("Time %.2f    %.0f m to finish"), R.Time, FMath::Max(0.0, RiderSim::Slope::Active().Finish - R.Pos.X)));
	Line(FString::Printf(TEXT("Score %d"), R.Score));
	if (R.LastPoints > 0)
	{
		Line(FString::Printf(TEXT("%s  +%d%s"), UTF8_TO_TCHAR(R.LastTrick.c_str()), R.LastPoints, R.bLastRepeat ? TEXT(" (repeat)") : TEXT("")));
	}
	const std::string Now = R.CurrentTrick();
	if (!Now.empty())
	{
		Line(FString(UTF8_TO_TCHAR(Now.c_str())), FLinearColor(0.0f, 0.15f, 0.9f));
	}
	if (R.Combo > 0)
	{
		Line(FString::Printf(TEXT("COMBO  %d x %.1f   %.1f s"), R.ComboPoints, R.ComboFactor(), R.ComboLeft), FLinearColor(0.5f, 0.0f, 0.5f));
	}
	if (R.Rail >= 0)
	{
		Line(R.Charge > 0.0 ? TEXT("RAIL   release jump") : TEXT("RAIL   steer: slide   W/S: press   jump + spin: off"), FLinearColor(0.7f, 0.3f, 0.0f));
	}
	if (R.bRush)
	{
		Line(FString::Printf(TEXT("RUSH  unlimited boost  %.1f s"), R.RushLeft), FLinearColor(1.0f, 0.2f, 0.0f));
	}
	if (R.CrashLeft > 0.0)
	{
		Line(FString::Printf(TEXT("CRASH  -%.0f"), R.T.CrashPenalty), FLinearColor::Red);
	}
	if (R.bFinished)
	{
		Line(FString::Printf(TEXT("FINISH   time %.2f   score %d   (R or Triangle: restart)"), R.Time, R.Score), FLinearColor::Blue);
	}

	const double Wind = FMath::Max3(FMath::Abs(R.WindYaw), FMath::Abs(R.WindFlip), R.WindGrab);
	if (!R.bAir && Wind > 0.05)
	{
		Line(FString::Printf(TEXT("TRICK CHARGE %.0f%%"), Wind * 100.0), Wind > 0.95 ? FLinearColor::Red : FLinearColor::Black);
	}

	const float Width = 300.0f;
	const float Bottom = Canvas->ClipY - 50.0f;
	const bool bTuck = R.bTucked && !R.bAir;
	DrawText(bTuck ? TEXT("TUCK ON") : TEXT("TUCK (W / stick up)"), bTuck ? FLinearColor(0.0f, 0.15f, 0.9f) : FLinearColor::Black,
		30.0f, Bottom - 54.0f, GEngine->GetMediumFont(), bTuck ? 1.6f : 1.2f);
	DrawRect(FLinearColor(0.0f, 0.0f, 0.0f, 0.5f), 30.0f, Bottom, Width, 18.0f);
	DrawRect(FLinearColor(1.0f, 0.45f, 0.0f), 30.0f, Bottom, Width * static_cast<float>(R.Boost), 18.0f);
	DrawText(R.bBoosting ? TEXT("BOOST ON") : R.bBoostEmpty ? TEXT("BOOST EMPTY - do tricks") : TEXT("BOOST (Shift / R2)"),
		R.bBoosting ? FLinearColor(1.0f, 0.3f, 0.0f) : FLinearColor::Black, 30.0f, Bottom - 24.0f, GEngine->GetMediumFont(), 1.2f);

	if (Pawn->bShowStats)
	{
		const FString Stats = FString::Printf(TEXT("fps %.0f   x %.0f   side %.1f   heading %.0f   yaw %.0f   flip %.0f   air %.2f (last %.2f)   crashes %d"),
			1.0 / FMath::Max(0.0001, static_cast<double>(GetWorld()->GetDeltaSeconds())), R.Pos.X, R.Pos.Y - RiderSim::Slope::Center(R.Pos.X),
			R.Heading, R.Yaw, R.Flip, R.AirTime, R.LastAirTime, R.Crashes);
		DrawText(Stats, FLinearColor::Black, 30.0f, Bottom + 24.0f, GEngine->GetMediumFont(), 1.0f);
	}
	DrawMenu(Pawn->GetMenu());
}

void ASlopeHUD::DrawMenu(const FDebugMenu& Menu)
{
	if (!Menu.IsOpen())
	{
		return;
	}
	const TArray<FDebugMenu::FItem>& Items = Menu.GetItems();
	const float RowHeight = FMath::Min(24.0f, (Canvas->ClipY - 90.0f) / Items.Num());
	const float Width = 460.0f;
	const float Left = Canvas->ClipX - Width - 20.0f;
	float Y = 20.0f;
	DrawRect(FLinearColor(0.0f, 0.0f, 0.02f, 0.8f), Left, Y, Width, RowHeight * Items.Num() + 58.0f);
	DrawText(TEXT("DEBUG MENU"), FLinearColor(1.0f, 0.6f, 0.1f), Left + 14.0f, Y + 6.0f, GEngine->GetMediumFont(), 1.2f);
	DrawText(TEXT("Up/Down: select   Left/Right: change   Enter: start   M: close"), FLinearColor::Gray, Left + 14.0f, Y + 28.0f,
		GEngine->GetSmallFont(), 1.0f);
	Y += 50.0f;
	for (int32 Index = 0; Index < Items.Num(); ++Index)
	{
		const bool bSelected = Index == Menu.GetSelected();
		if (bSelected)
		{
			DrawRect(FLinearColor(0.1f, 0.25f, 0.6f, 0.9f), Left, Y, Width, RowHeight);
		}
		const FLinearColor Color = bSelected ? FLinearColor::White : FLinearColor(0.75f, 0.8f, 0.85f);
		DrawText(Items[Index].Label, Color, Left + 14.0f, Y + 2.0f, GEngine->GetMediumFont(), 1.0f);
		if (Items[Index].Value)
		{
			DrawText(Items[Index].Value(), Color, Left + 270.0f, Y + 2.0f, GEngine->GetMediumFont(), 1.0f);
		}
		Y += RowHeight;
	}
}
