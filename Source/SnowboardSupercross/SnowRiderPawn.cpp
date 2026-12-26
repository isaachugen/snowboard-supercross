#include "SnowRiderPawn.h"

#include "Camera/CameraComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "SlopeGameMode.h"
#include "SlopeHUD.h"
#include "SnowField.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr double StepTime = 1.0 / 120.0;

	FVector ToUnreal(const RiderSim::Vec& V)
	{
		return FVector(V.X, V.Y, V.Z) * 100.0; // Metres to centimetres.
	}
}

ASnowRiderPawn::ASnowRiderPawn()
{
	PrimaryActorTick.bCanEverTick = true;

	Base = CreateDefaultSubobject<USceneComponent>(TEXT("Base"));
	SetRootComponent(Base);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	const auto MakeBox = [this](const TCHAR* Name, const FVector& Location, const FVector& Scale)
	{
		UStaticMeshComponent* Box = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Box->SetupAttachment(Base);
		Box->SetRelativeLocation(Location);
		Box->SetRelativeScale3D(Scale);
		Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Box->SetStaticMesh(Cube.Object);
		return Box;
	};
	Board = MakeBox(TEXT("Board"), FVector(0.0, 0.0, 4.0), FVector(1.6, 0.3, 0.05));
	Body = MakeBox(TEXT("Body"), FVector(0.0, 0.0, 85.0), FVector(0.35, 0.5, 1.5));

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(Base);
	Camera->SetUsingAbsoluteLocation(true);
	Camera->SetUsingAbsoluteRotation(true);
}

void ASnowRiderPawn::SetStartOffset(double Metres)
{
	StartOffset = Metres;
	Restart();
}

void ASnowRiderPawn::BeginPlay()
{
	Super::BeginPlay();
	FDebugMenu::Load(Rider.T);
	BuildMenu();
	Restart();
}

void ASnowRiderPawn::BuildMenu()
{
	const auto OnOff = [](bool bOn) { return FString(bOn ? TEXT("ON") : TEXT("off")); };
	Menu.Add(TEXT("Course"), [] { return FString(ANSI_TO_TCHAR(RiderSim::Slope::Active().Name)); }, [this](int32 Direction)
	{
		if (ASlopeGameMode* Mode = GetWorld()->GetAuthGameMode<ASlopeGameMode>())
		{
			const int32 Count = static_cast<int32>(RiderSim::Slope::All().size());
			Mode->SetCourse((RiderSim::Slope::Selected() + Direction + Count) % Count);
		}
	});
	Menu.Add(TEXT("Restart run"), nullptr, [this](int32) { Restart(); Menu.Close(); });
	Menu.Add(TEXT("Move on course"), [this] { return FString::Printf(TEXT("%.0f m"), Rider.Pos.X); },
		[this](int32 Direction) { MoveAlongCourse(Direction * 100.0); });
	Menu.Add(TEXT("Game speed"), [this] { return FString::Printf(TEXT("%.2f x"), GameSpeed); },
		[this](int32 Direction) { GameSpeed = FMath::Clamp(GameSpeed + Direction * 0.25, 0.25, 2.0); });
	Menu.Add(TEXT("Unlimited boost"), [this, OnOff] { return OnOff(bFreeBoost); }, [this](int32) { bFreeBoost = !bFreeBoost; });
	Menu.Add(TEXT("No crashes"), [this, OnOff] { return OnOff(Rider.bNoCrash); }, [this](int32) { Rider.bNoCrash = !Rider.bNoCrash; });
	Menu.Add(TEXT("Show numbers"), [this, OnOff] { return OnOff(bShowStats); }, [this](int32) { bShowStats = !bShowStats; });
	Menu.Add(TEXT("Camera shake"), [this] { return FString::Printf(TEXT("%.1f"), CameraShake); },
		[this](int32 Direction) { CameraShake = FMath::Clamp(CameraShake + 0.1f * Direction, 0.0f, 3.0f); });
	Menu.Add(TEXT("Camera movement (C)"), [this, OnOff] { return CameraMotion > 0.0f ? FString::Printf(TEXT("%.1f"), CameraMotion) : OnOff(false); },
		[this](int32 Direction) { ChangeCameraMotion(Direction); });
	Menu.AddTuning(Rider.T);
	Menu.Add(TEXT("Save feel values"), nullptr, [this](int32)
	{
		const bool bSaved = FDebugMenu::Save(Rider.T);
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 3.0f, FColor::Orange, bSaved ? TEXT("Saved in Saved/DebugTuning.txt") : TEXT("The values were not saved"));
		}
	});
	Menu.Add(TEXT("Reset feel values"), nullptr, [this](int32) { Rider.T = RiderSim::Tuning(); });
}

void ASnowRiderPawn::ChangeCameraMotion(int32 Direction)
{
	CameraMotion = FMath::Clamp(CameraMotion + 0.5f * Direction, 0.0f, 2.0f);
	SaveConfig(); // The game remembers the choice.
}

void ASnowRiderPawn::MoveAlongCourse(double Metres)
{
	const double X = FMath::Clamp(Rider.Pos.X + Metres, 5.0, RiderSim::Slope::Active().Finish - 50.0);
	Restart();
	const double Y = RiderSim::Slope::Center(X) + StartOffset;
	Rider.Pos = {X, Y, RiderSim::Slope::Height(X, Y)};
	UpdateRider(0.0f, true);
	UpdateCamera(0.0f, true);
}

void ASnowRiderPawn::Restart()
{
	// Test options stay the same after a restart.
	const RiderSim::Tuning Tuning = Rider.T;
	const bool bNoCrash = Rider.bNoCrash;
	Rider = RiderSim::Rider();
	Rider.T = Tuning;
	Rider.bNoCrash = bNoCrash;
	Rider.Pos.Y = StartOffset;
	TimeLeft = 0.0;
	bWasOnSnow = false;
	UpdateRider(0.0f, true);
	UpdateCamera(0.0f, true);
}

void ASnowRiderPawn::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC)
	{
		return;
	}
	if (Menu.Update(*PC, DeltaSeconds))
	{
		return; // The run waits while the menu is open.
	}
	const ASlopeHUD* Display = Cast<ASlopeHUD>(PC->GetHUD());
	if (PC->WasInputKeyJustPressed(EKeys::C))
	{
		CameraMotion = CameraMotion > 0.0f ? 0.0f : 1.0f;
		SaveConfig();
	}
	if (Display && Display->IsCountdown())
	{
		UpdateCamera(DeltaSeconds, false);
		return;
	}
	if (PC->WasInputKeyJustPressed(EKeys::Gamepad_Special_Right) || PC->WasInputKeyJustPressed(EKeys::Tab))
	{
		Layout = Layout == ERiderLayout::Modern ? ERiderLayout::Classic : ERiderLayout::Modern;
	}
	const FRiderInput Input = FRiderInput::Read(*PC, Layout);
	if (Input.bRestart)
	{
		Restart();
		return;
	}

	RiderSim::Controls Controls;
	Controls.Steer = Input.Steer.X;
	// In the Classic layout one stick steers and spins, so on the snow it charges a spin only in a crouch.
	if (Rider.bAir || Input.bCrouch || Layout == ERiderLayout::Modern)
	{
		Controls.SpinYaw = Input.Spin.X;
		Controls.SpinFlip = Input.Spin.Y;
	}
	Controls.bCrouch = Input.bCrouch;
	Controls.bTuck = Input.Steer.Y > 0.5;
	Controls.bBoost = Input.bBoost;
	Controls.Lean = Input.Steer.Y;
	Controls.bGrabFront = Input.bL1;
	Controls.bGrabRear = Input.bR1 || (Layout == ERiderLayout::Classic && Input.bR2);
	Controls.bGrabBoth = Input.bL2;

	// Fixed steps make the movement equal at every frame rate.
	if (bFreeBoost)
	{
		Rider.Boost = 1.0;
	}
	TimeLeft += FMath::Min(DeltaSeconds, 0.1f) * GameSpeed;
	while (TimeLeft >= StepTime)
	{
		Rider.Step(Controls, StepTime);
		TimeLeft -= StepTime;
	}

	const double Height = Rider.bAir ? 1.5 : Rider.bTucked ? 0.75 : Input.bCrouch ? 0.9 : 1.5;
	Body->SetRelativeScale3D(FVector(0.35, 0.5, Height));
	Body->SetRelativeLocation(FVector(0.0, 0.0, 10.0 + 50.0 * Height));
	// The body twists away from the spin while it charges.
	Body->SetRelativeRotation(Rider.bAir ? FRotator::ZeroRotator : FRotator(12.0 * Rider.WindFlip, -45.0 * Rider.WindYaw, 0.0));
	PressSnow(Input.Steer.X);
	UpdateRider(DeltaSeconds, false);
	UpdateCamera(DeltaSeconds, false);
}

void ASnowRiderPawn::PressSnow(double Steer)
{
	if (!Snow.IsValid())
	{
		TActorIterator<ASnowField> It(GetWorld());
		Snow = It ? *It : nullptr;
	}
	const FVector2D Now(Rider.Pos.X, Rider.Pos.Y);
	const bool bOnSnow = !Rider.bAir && Rider.Rail < 0;
	if (bOnSnow && Snow.IsValid())
	{
		if (!bWasOnSnow && Rider.Impact > 0.15)
		{
			Snow->Press(Now, Now, 0.4 + 0.6 * Rider.Impact, 0.16 + 0.16 * Rider.Impact); // Landing mark.
		}
		// A hard turn cuts a wider and deeper groove.
		const double Carve = FMath::Abs(Steer);
		Snow->Press(bWasOnSnow ? LastPress : Now, Now, 0.20 + 0.10 * Carve, 0.14 + 0.08 * Carve);
	}
	bWasOnSnow = bOnSnow;
	LastPress = Now;
}

void ASnowRiderPawn::UpdateRider(float DeltaSeconds, bool bSnap)
{
	// Direction of the board without tricks. In the air, use the course without ramps, so that
	// the rider does not tilt when a ramp passes below.
	FVector Forward, Up;
	if (Rider.bAir)
	{
		const double Heading = FMath::DegreesToRadians(Rider.Heading);
		Up = FVector(RiderSim::Slope::Active().Grade * 0.6, 0.0, 1.0).GetSafeNormal();
		Forward = FVector::VectorPlaneProject(FVector(FMath::Cos(Heading), FMath::Sin(Heading), 0.0), Up).GetSafeNormal();
	}
	else
	{
		Up = ToUnreal(RiderSim::Slope::Normal(Rider.Pos.X, Rider.Pos.Y)).GetSafeNormal();
		Forward = ToUnreal(Rider.Forward()).GetSafeNormal();
	}
	const FQuat Wanted = FRotationMatrix::MakeFromXZ(Forward, Up).ToQuat();
	BaseRotation = bSnap ? Wanted : FMath::QInterpTo(BaseRotation, Wanted, DeltaSeconds, Rider.bAir ? 5.0f : 22.0f);

	// The rider spins around the body, and flips over the board direction at take-off.
	// So a front flip always goes forward, also during a spin. FRotator pitch is nose up.
	FQuat Trick = FQuat::Identity;
	if (Rider.CrashLeft > 0.0)
	{
		Trick = FRotator(0.0, 0.0, 90.0).Quaternion();
	}
	else
	{
		Trick = FRotator(-Rider.Flip, 0.0, 0.0).Quaternion() * FRotator(0.0, Rider.Yaw, 0.0).Quaternion();
	}
	const FQuat Rotation = BaseRotation * Trick;

	// Rotate around the middle of the body, not the feet.
	const FVector Middle(0.0, 0.0, Rider.CrashLeft > 0.0 ? 20.0 : 85.0);
	Sink = bSnap ? 0.0 : FMath::FInterpTo(Sink, Rider.bAir || Rider.Rail >= 0 ? 0.0 : 12.0, static_cast<double>(DeltaSeconds), 15.0);
	const FVector Location = ToUnreal(Rider.Pos) + BaseRotation.RotateVector(Middle) - Rotation.RotateVector(Middle)
		- FVector(0.0, 0.0, Sink);
	SetActorLocationAndRotation(Location, Rotation);
}

void ASnowRiderPawn::UpdateCamera(float DeltaSeconds, bool bSnap)
{
	const FVector Location = ToUnreal(Rider.Pos);

	// The camera follows the direction of travel, not the spin.
	const FVector Travel = ToUnreal(Rider.Vel).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
	LookDirection = bSnap ? Travel : FMath::VInterpTo(LookDirection, Travel, DeltaSeconds, 4.0f).GetSafeNormal();

	// In a tuck the camera goes low and near the rider.
	const bool bTuck = Rider.bTucked && !Rider.bAir;
	TuckView = bSnap ? 0.0f : FMath::FInterpTo(TuckView, bTuck ? 1.0f : 0.0f, DeltaSeconds, bTuck ? 6.0f : 3.0f);
	const double Back = FMath::Lerp(750.0, 430.0, static_cast<double>(TuckView));
	const double High = FMath::Lerp(300.0, 130.0, static_cast<double>(TuckView));
	FVector Eye = Location - LookDirection * Back + FVector(0.0, 0.0, High);
	const double Lowest = (RiderSim::Slope::Height(Eye.X / 100.0, Eye.Y / 100.0) + 0.9) * 100.0;
	Eye.Z = FMath::Max(Eye.Z, Lowest);
	const FVector Target = Location + LookDirection * 500.0 + FVector(0.0, 0.0, 100.0);
	FRotator View = (Target - Eye).Rotation();

	// Shake: speed on the snow, more in a tuck or boost, plus take-off and landing.
	const double Speed = FMath::GetMappedRangeValueClamped(FVector2D(120.0, 270.0), FVector2D(0.0, 1.0), Rider.SpeedKmh());
	const double Ground = Rider.bAir ? 0.15 : 0.35 + 0.35 * TuckView + (Rider.bBoosting ? 0.35 : 0.0);
	const double Shake = CameraShake * (Speed * Ground + 0.5 * Rider.Kick + 1.6 * Rider.Impact);
	const float Clock = static_cast<float>(GetWorld()->GetTimeSeconds()) * 11.0f;
	const auto Noise = [Clock](float Offset) { return static_cast<double>(FMath::PerlinNoise1D(Clock + Offset)); };
	Eye += FVector(0.0, Noise(17.3f), Noise(41.7f)) * (9.0 * Shake);
	View += FRotator(Noise(73.1f) * 1.1, Noise(97.9f) * 0.8, Noise(131.3f) * 1.6) * Shake;

	// Soft movement, as if a person holds the camera. The player can turn it off with C.
	const double TravelAngle = FMath::Atan2(Rider.Vel.Y, Rider.Vel.X);
	if (bSnap)
	{
		Motion.Reset();
	}
	else if (DeltaSeconds > 0.0f)
	{
		const double SideForce = Rider.Vel.Size() * FMath::FindDeltaAngleRadians(LastTravelAngle, TravelAngle) / DeltaSeconds;
		Motion.Step(Rider.Vel.Size(), SideForce, Rider.Impact, Rider.bAir, DeltaSeconds);
	}
	LastTravelAngle = TravelAngle;
	const FVector RightSide = FVector::CrossProduct(FVector::UpVector, LookDirection).GetSafeNormal();
	Eye += (RightSide * Motion.Side + FVector::UpVector * Motion.Up) * (100.0 * CameraMotion);
	Eye.Z = FMath::Max(Eye.Z, Lowest);
	View += FRotator(Motion.Pitch, Motion.Yaw, Motion.Roll) * CameraMotion;
	Camera->SetWorldLocationAndRotation(Eye, View);

	// A wider view increases the sense of speed.
	const float WantedFov = static_cast<float>(FMath::GetMappedRangeValueClamped(FVector2D(60.0, 250.0), FVector2D(85.0, 105.0),
		Rider.SpeedKmh()) + 12.0 * TuckView + 14.0 * Rider.Kick + (Rider.bBoosting ? 6.0 : 0.0));
	Camera->SetFieldOfView(bSnap ? WantedFov : FMath::FInterpTo(Camera->FieldOfView, WantedFov, DeltaSeconds, Rider.Kick > 0.3 ? 12.0f : 5.0f));
}
