#include "SlopeHUD.h"

#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/SlateRenderer.h"
#include "SnowEffects.h"
#include "SnowRiderPawn.h"
#include "Styling/CoreStyle.h"
#if __has_include("GlobalRenderResources.h")
#include "GlobalRenderResources.h"
#else
#include "RenderUtils.h"
#endif

namespace SlopeHudData
{
	/** HudLayout uses screen colours. The Canvas uses linear colours. */
	FLinearColor ToCanvasColor(const HudLayout::Rgba& C)
	{
		const auto Byte = [](float Value) { return static_cast<uint8>(FMath::RoundToInt32(FMath::Clamp(Value, 0.0f, 1.0f) * 255.0f)); };
		FLinearColor Color = FLinearColor::FromSRGBColor(FColor(Byte(C.R), Byte(C.G), Byte(C.B)));
		Color.A = C.A;
		return Color;
	}

	FName FontName(HudLayout::Font Style)
	{
		return Style == HudLayout::Font::Black ? FName(TEXT("Black")) : Style == HudLayout::Font::Bold ? FName(TEXT("Bold")) : FName(TEXT("Regular"));
	}
}

ASlopeHUD::ASlopeHUD()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork; // After the rider has moved.
}

void ASlopeHUD::BeginPlay()
{
	Super::BeginPlay();
	Race.CountdownTime = Race.Countdown = FMath::Clamp(static_cast<double>(CountdownSeconds), 0.0, 10.0);
}

void ASlopeHUD::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	ASnowRiderPawn* Pawn = Cast<ASnowRiderPawn>(GetOwningPawn());
	if (!Pawn)
	{
		return;
	}
	if (!IsValid(Effects) || Effects->GetRiderPawn() != Pawn)
	{
		Effects = ASnowEffects::For(Pawn);
	}
	Race.Update(Pawn->GetRider(), static_cast<double>(DeltaSeconds), Pawn->GetMenu().IsOpen());
}

void ASlopeHUD::DrawHUD()
{
	Super::DrawHUD();
	const ASnowRiderPawn* Pawn = Cast<ASnowRiderPawn>(GetOwningPawn());
	if (!Pawn || !Canvas)
	{
		return;
	}
	DrawRace(*Pawn);
	if (Pawn->bShowStats)
	{
		DrawStats(*Pawn);
	}
	DrawMenu(Pawn->GetMenu());
}

void ASlopeHUD::DrawRace(const ASnowRiderPawn& Pawn)
{
	std::vector<double> Others;
	for (TActorIterator<ASnowRiderPawn> It(GetWorld()); It; ++It)
	{
		if (*It != &Pawn)
		{
			Others.push_back(It->GetRider().Pos.X);
		}
	}
	// In split screen, ClipX and ClipY are the size of this player's view.
	HudLayout::Build(Shapes, Race, Pawn.GetRider(), static_cast<double>(Canvas->ClipX), static_cast<double>(Canvas->ClipY), Others);

	TArray<FCanvasUVTri> Triangles;
	Triangles.Reserve(static_cast<int32>(Shapes.Triangles.size() / 3));
	for (size_t Index = 0; Index + 2 < Shapes.Triangles.size(); Index += 3)
	{
		const HudLayout::Vertex& A = Shapes.Triangles[Index];
		const HudLayout::Vertex& B = Shapes.Triangles[Index + 1];
		const HudLayout::Vertex& C = Shapes.Triangles[Index + 2];
		FCanvasUVTri& Triangle = Triangles.AddDefaulted_GetRef();
		Triangle.V0_Pos = FVector2D(A.X, A.Y);
		Triangle.V1_Pos = FVector2D(B.X, B.Y);
		Triangle.V2_Pos = FVector2D(C.X, C.Y);
		Triangle.V0_UV = Triangle.V1_UV = Triangle.V2_UV = FVector2D(0.5, 0.5);
		Triangle.V0_Color = SlopeHudData::ToCanvasColor(A.C);
		Triangle.V1_Color = SlopeHudData::ToCanvasColor(B.C);
		Triangle.V2_Color = SlopeHudData::ToCanvasColor(C.C);
	}
	if (!Triangles.IsEmpty())
	{
		FCanvasTriangleItem Item(Triangles, GWhiteTexture);
		Item.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Item);
	}

	if (!FSlateApplication::IsInitialized())
	{
		return;
	}
	const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	for (const HudLayout::Text& Text : Shapes.Texts)
	{
		// Slate font sizes are points: 72 for each 96 pixels. An animation changes Scale, not the size,
		// because each new size makes new letters in the font memory.
		const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle(SlopeHudData::FontName(Text.Style), Text.Size * 0.75f);
		const FString Words(UTF8_TO_TCHAR(Text.Words.c_str()));
		const auto Size = Measure->Measure(Words, Font);
		const double Wide = static_cast<double>(Size.X) * Text.Scale;
		const double High = static_cast<double>(Size.Y) * Text.Scale;
		const double Shift = Text.Side == HudLayout::Align::Left ? 0.0 : Text.Side == HudLayout::Align::Center ? 0.5 : 1.0;
		FCanvasTextItem Item(FVector2D(Text.X - Wide * Shift, Text.Y - High * 0.5), FText::FromString(Words), Font, SlopeHudData::ToCanvasColor(Text.C));
		Item.Scale = FVector2D(Text.Scale, Text.Scale);
		Item.BlendMode = SE_BLEND_Translucent;
		const double Drop = FMath::Max(1.0, Text.Size / 24.0);
		Item.EnableShadow(FLinearColor(0.002f, 0.005f, 0.012f, 0.5f * Text.C.A), FVector2D(Drop, Drop));
		Canvas->DrawItem(Item);
	}
}

void ASlopeHUD::DrawStats(const ASnowRiderPawn& Pawn)
{
	const RiderSim::Rider& R = Pawn.GetRider();
	const FString Stats = FString::Printf(TEXT("fps %.0f   x %.0f   side %.1f   heading %.0f   yaw %.0f   flip %.0f   air %.2f (last %.2f)   crashes %d"),
		1.0 / FMath::Max(0.0001, static_cast<double>(GetWorld()->GetDeltaSeconds())), R.Pos.X, R.Pos.Y - RiderSim::Slope::Center(R.Pos.X),
		R.Heading, R.Yaw, R.Flip, R.AirTime, R.LastAirTime, R.Crashes);
	DrawRect(FLinearColor(0.0f, 0.0f, 0.02f, 0.8f), 0.0f, Canvas->ClipY - 20.0f, Canvas->ClipX, 20.0f);
	DrawText(Stats, FLinearColor::White, 30.0f, Canvas->ClipY - 18.0f, GEngine->GetMediumFont(), 1.0f);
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
