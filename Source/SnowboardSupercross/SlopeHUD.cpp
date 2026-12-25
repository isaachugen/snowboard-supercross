#include "SlopeHUD.h"

#include "Engine/Canvas.h"
#include "Engine/Engine.h"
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
	Line(FString::Printf(TEXT("%.0f km/h"), R.SpeedKmh()));
	Line(FString::Printf(TEXT("Time %.2f    %.0f m to finish"), R.Time, FMath::Max(0.0, RiderSim::Slope::Finish - R.Pos.X)));
	Line(FString::Printf(TEXT("Score %d"), R.Score));
	if (R.LastPoints > 0)
	{
		Line(FString::Printf(TEXT("Last: spin %d, flips %d%s   +%d%s   air %.1f s"), R.LastSpin, R.LastFlips,
			R.bLastGrab ? TEXT(", grab") : TEXT(""), R.LastPoints, R.bLastRepeat ? TEXT(" (repeat)") : TEXT(""), R.LastAirTime));
	}
	if (R.CrashLeft > 0.0)
	{
		Line(FString::Printf(TEXT("CRASH  -%d"), R.T.CrashPenalty), FLinearColor::Red);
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
}
