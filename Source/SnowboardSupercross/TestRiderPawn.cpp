#include "TestRiderPawn.h"

#include "Camera/CameraComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr double MoveSpeed = 1200.0;  // cm/s
	constexpr double BoostFactor = 2.0;
	constexpr double TurnRate = 120.0;    // degrees/s
	constexpr double JumpSpeed = 900.0;   // cm/s
	constexpr double Gravity = 1800.0;    // cm/s^2
	constexpr double SpinRate = 650.0;    // degrees/s, start value from PLAN.md
}

ATestRiderPawn::ATestRiderPawn()
{
	PrimaryActorTick.bCanEverTick = true;

	// The actor origin is on the ground, below the box.
	Base = CreateDefaultSubobject<USceneComponent>(TEXT("Base"));
	SetRootComponent(Base);

	Box = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Box"));
	Box->SetupAttachment(Base);
	Box->SetRelativeLocation(FVector(0.0, 0.0, 50.0));
	Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (Cube.Succeeded())
	{
		Box->SetStaticMesh(Cube.Object);
	}

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(Base);
	Camera->SetRelativeLocationAndRotation(FVector(-700.0, 0.0, 350.0), FRotator(-18.0, 0.0, 0.0));
}

void ATestRiderPawn::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC)
	{
		return;
	}
	// The Options button changes the layout for this player.
	if (PC->WasInputKeyJustPressed(EKeys::Gamepad_Special_Right) || PC->WasInputKeyJustPressed(EKeys::Tab))
	{
		Layout = Layout == ERiderLayout::Modern ? ERiderLayout::Classic : ERiderLayout::Modern;
	}
	Input = FRiderInput::Read(*PC, Layout);
	bSeenGamepad |= Input.bFromGamepad;

	// In the Classic layout, the left stick spins the rider in the air and does not steer.
	const bool bInAir = GetActorLocation().Z > 0.0;
	if (!bInAir || Layout == ERiderLayout::Modern)
	{
		AddActorWorldRotation(FRotator(0.0, Input.Steer.X * TurnRate * DeltaSeconds, 0.0));
	}

	FVector Location = GetActorLocation();
	const double Speed = MoveSpeed * (Input.bBoost ? BoostFactor : 1.0);
	Location += GetActorForwardVector() * Input.Steer.Y * Speed * DeltaSeconds;

	// Hold Cross to crouch. Release Cross to jump.
	const bool bOnGround = Location.Z <= 0.0 && VerticalSpeed <= 0.0;
	if (bOnGround && bWasCrouched && !Input.bCrouch)
	{
		VerticalSpeed = JumpSpeed;
	}
	else if (!bOnGround)
	{
		VerticalSpeed -= Gravity * DeltaSeconds;
	}
	bWasCrouched = Input.bCrouch;

	Location.Z += VerticalSpeed * DeltaSeconds;
	if (Location.Z <= 0.0)
	{
		Location.Z = 0.0;
		VerticalSpeed = 0.0;
		Box->SetRelativeRotation(FRotator::ZeroRotator);
	}
	else
	{
		// Only the box rotates. The camera stays level.
		Box->AddLocalRotation(FRotator(-Input.Spin.Y, Input.Spin.X, 0.0) * (SpinRate * DeltaSeconds));
	}
	SetActorLocation(Location);

	const double Height = Input.bCrouch ? 0.5 : 1.0;
	Box->SetRelativeScale3D(FVector(1.0, 1.0, Height));
	Box->SetRelativeLocation(FVector(0.0, 0.0, 50.0 * Height));
}
