#include "SnowRiderPawn.h"

#include "Camera/CameraComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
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
	Restart();
}

void ASnowRiderPawn::Restart()
{
	Rider = RiderSim::Rider();
	Rider.Pos.Y = StartOffset;
	TimeLeft = 0.0;
	UpdateView(0.0f, true);
}

void ASnowRiderPawn::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC)
	{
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
	Controls.bGrab = Input.bL1 || Input.bR1 || Input.bL2 || (Layout == ERiderLayout::Classic && Input.bR2);

	// Fixed steps make the movement equal at every frame rate.
	TimeLeft += FMath::Min(DeltaSeconds, 0.1f);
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
	UpdateView(DeltaSeconds, false);
}

void ASnowRiderPawn::UpdateView(float DeltaSeconds, bool bSnap)
{
	const RiderSim::Vec Normal = RiderSim::Slope::Normal(Rider.Pos.X, Rider.Pos.Y);
	const FVector Forward = ToUnreal(Rider.Forward()).GetSafeNormal();
	const FVector Up = Rider.bAir ? FVector::UpVector : ToUnreal(Normal).GetSafeNormal();
	FQuat Rotation = FRotationMatrix::MakeFromXZ(Forward, Up).ToQuat();
	if (Rider.CrashLeft <= 0.0)
	{
		// FRotator pitch is nose up, so a front flip is negative.
		Rotation = Rotation * FRotator(0.0, Rider.Yaw, 0.0).Quaternion() * FRotator(-Rider.Flip, 0.0, 0.0).Quaternion();
	}
	else if (!Rider.bAir)
	{
		Rotation = Rotation * FRotator(0.0, 0.0, 90.0).Quaternion();
	}
	const FVector Location = ToUnreal(Rider.Pos);
	SetActorLocationAndRotation(Location, Rotation);

	// The camera follows the direction of travel, not the spin.
	const FVector Travel = ToUnreal(Rider.Vel).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
	LookDirection = bSnap ? Travel : FMath::VInterpTo(LookDirection, Travel, DeltaSeconds, 4.0f).GetSafeNormal();
	FVector Eye = Location - LookDirection * 750.0 + FVector(0.0, 0.0, 300.0);
	const double Lowest = (RiderSim::Slope::Height(Eye.X / 100.0, Eye.Y / 100.0) + 1.2) * 100.0;
	Eye.Z = FMath::Max(Eye.Z, Lowest);
	const FVector Target = Location + LookDirection * 500.0 + FVector(0.0, 0.0, 100.0);
	Camera->SetWorldLocationAndRotation(Eye, (Target - Eye).Rotation());

	// A wider view at high speed increases the sense of speed.
	const float WantedFov = static_cast<float>(FMath::GetMappedRangeValueClamped(FVector2D(60.0, 250.0), FVector2D(85.0, 110.0), Rider.SpeedKmh()) + 14.0 * Rider.Kick);
	Camera->SetFieldOfView(bSnap ? WantedFov : FMath::FInterpTo(Camera->FieldOfView, WantedFov, DeltaSeconds, Rider.Kick > 0.3 ? 12.0f : 3.0f));
}
