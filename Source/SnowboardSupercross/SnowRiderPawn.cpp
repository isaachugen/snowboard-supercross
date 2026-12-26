#include "SnowRiderPawn.h"

#include "Camera/CameraComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MusicPlayer.h"
#include "ReferenceSkeleton.h"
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

	FQuat ToUnrealTurn(const RiderPose::Quat& Q)
	{
		return FQuat(Q.X, Q.Y, Q.Z, Q.W).GetNormalized();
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

	Skin = CreateDefaultSubobject<UPoseableMeshComponent>(TEXT("Skin"));
	Skin->SetupAttachment(Base);
	Skin->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Skin->SetCanEverAffectNavigation(false);
	Skin->SetBoundsScale(1.8f); // The box of the mesh does not know the poses, the hair and the scarf.
	Skin->SetVisibility(false);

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
	LoadModels();
	FDebugMenu::Load(Rider.T);
	BuildMenu();
	Restart();
}

void ASnowRiderPawn::LoadModels()
{
	// Scripts/mac.sh imports the models. Without all of them, the rider stays a box on a box.
	TArray<UStaticMesh*> Meshes;
	for (int32 Index = 0; Index < RiderPose::PartCount; ++Index)
	{
		const FString Model = FString::Printf(TEXT("SM_%s"), ANSI_TO_TCHAR(RiderPose::PartModel(Index)));
		const FString Path = FString::Printf(TEXT("/Game/Generated/%s.%s"), *Model, *Model);
		UStaticMesh* Found = LoadObject<UStaticMesh>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Found)
		{
			UE_LOG(LogTemp, Warning, TEXT("RIDER: %s is missing. The rider is a box."), *Model);
			return;
		}
		Meshes.Add(Found);
	}
	if (LoadSkin())
	{
		Meshes.SetNum(RiderPose::Board + 1); // The clothes hide the other parts.
	}
	for (UStaticMesh* PartMesh : Meshes)
	{
		UStaticMeshComponent* Piece = NewObject<UStaticMeshComponent>(this);
		Piece->SetupAttachment(Base);
		Piece->SetStaticMesh(PartMesh);
		Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Piece->SetCanEverAffectNavigation(false);
		Piece->RegisterComponent();
		Parts.Add(Piece);
	}
	Board->SetVisibility(false);
	Body->SetVisibility(false);
	bHasModels = true;
}

bool ASnowRiderPawn::LoadSkin()
{
	// Scripts/import_rider.py makes this asset. Without it, the rider has separate body parts.
	USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Generated/SK_Rider.SK_Rider"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Mesh)
	{
		UE_LOG(LogTemp, Warning, TEXT("RIDER: SK_Rider is missing. The rider has separate parts."));
		return false;
	}
	TMap<FName, int32> Known;
	for (int32 Index = 0; Index < ClothWind::BoneCount; ++Index)
	{
		char Name[32];
		ClothWind::BoneName(Index, Name);
		Known.Add(FName(ANSI_TO_TCHAR(Name)), Index);
	}
	const FReferenceSkeleton& Bones = Mesh->GetRefSkeleton();
	int32 Found = 0;
	SkinBones.Reset();
	SkinRest.Reset();
	for (int32 Index = 0; Index < Bones.GetNum(); ++Index)
	{
		const int32* Number = Known.Find(Bones.GetBoneName(Index));
		const int32 Parent = Bones.GetParentIndex(Index);
		const FTransform& Local = Bones.GetRefBonePose()[Index];
		SkinRest.Add(Parent == INDEX_NONE ? Local : Local * SkinRest[Parent]);
		SkinBones.Add(Number ? *Number : INDEX_NONE);
		Found += Number ? 1 : 0;
	}
	if (Found != ClothWind::BoneCount)
	{
		UE_LOG(LogTemp, Warning, TEXT("RIDER: SK_Rider has %d of %d bones. Import it again. The rider has separate parts."), Found, ClothWind::BoneCount);
		return false;
	}
	SkinNow = SkinRest;
	Skin->SetSkinnedAssetAndUpdate(Mesh);
	SkinLooks.Reset();
	for (int32 Slot = 0; Slot < Skin->GetNumMaterials(); ++Slot)
	{
		SkinLooks.Add(Skin->CreateAndSetMaterialInstanceDynamic(Slot));
	}
	Skin->SetVisibility(true);
	return true;
}

FString ASnowRiderPawn::GetGrabName() const
{
	return FString(ANSI_TO_TCHAR(RiderSim::Info(Rider.GrabNow).Name));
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
	// All players share one music.
	const auto FindMusic = [this]() -> AMusicPlayer*
	{
		TActorIterator<AMusicPlayer> It(GetWorld());
		return It ? *It : nullptr;
	};
	Menu.Add(TEXT("Music"), [FindMusic, OnOff] { const AMusicPlayer* Found = FindMusic(); return OnOff(Found && Found->IsOn()); },
		[FindMusic](int32) { if (AMusicPlayer* Found = FindMusic()) { Found->Toggle(); } });
	Menu.Add(TEXT("Music volume"), [FindMusic] { const AMusicPlayer* Found = FindMusic(); return FString::Printf(TEXT("%.1f"), Found ? Found->GetVolume() : 0.0f); },
		[FindMusic](int32 Direction) { if (AMusicPlayer* Found = FindMusic()) { Found->ChangeVolume(Direction); } });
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
	UpdateBody(FRiderInput(), 0.0f, true);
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

	UpdateBody(Input, DeltaSeconds, false);
	PressSnow(Input.Steer.X);
	UpdateRider(DeltaSeconds, false);
	UpdateCamera(DeltaSeconds, false);
}

void ASnowRiderPawn::UpdateBody(const FRiderInput& Input, float DeltaSeconds, bool bSnap)
{
	const bool bCrashed = Rider.CrashLeft > 0.0;
	CrashView = bSnap ? 0.0 : FMath::FInterpTo(CrashView, bCrashed ? 1.0 : 0.0, static_cast<double>(DeltaSeconds), bCrashed ? 16.0 : 9.0);
	if (!bHasModels)
	{
		const double Height = Rider.bAir ? 1.5 : Rider.bTucked ? 0.75 : Input.bCrouch ? 0.9 : 1.5;
		Body->SetRelativeScale3D(FVector(0.35, 0.5, Height));
		Body->SetRelativeLocation(FVector(0.0, 0.0, 10.0 + 50.0 * Height));
		// The body twists away from the spin while it charges.
		Body->SetRelativeRotation(Rider.bAir ? FRotator::ZeroRotator : FRotator(12.0 * Rider.WindFlip, -45.0 * Rider.WindYaw, 0.0));
		return;
	}

	PoseTime += DeltaSeconds;
	RiderPose::State Now;
	Now.bAir = Rider.bAir;
	Now.bCrouch = Input.bCrouch;
	Now.bTuck = Rider.bTucked;
	Now.bRail = Rider.Rail >= 0;
	Now.bCrash = bCrashed;
	Now.bSwitch = Rider.bSwitch;
	Now.Style = Rider.GrabNow;
	Now.Tweak = Rider.Tweak;
	Now.SlideYaw = Rider.SlideYaw;
	Now.PressPitch = Rider.PressPitch;
	Now.Steer = Input.Steer.X;
	Now.WindYaw = Rider.WindYaw;
	Now.WindFlip = Rider.WindFlip;
	Now.YawRate = Rider.YawRate / Rider.T.SpinRate;
	Now.FlipRate = Rider.FlipRate / Rider.T.SpinRate;
	Now.Impact = Rider.Impact;
	Now.Fast = FMath::Clamp(Rider.SpeedKmh() / 180.0, 0.0, 1.0);
	Now.Time = PoseTime;
	if (Rider.bAir && Rider.Vel.Z < 0.0)
	{
		// The legs open in the last 0.35 s before the snow.
		const double Above = Rider.Pos.Z - Rider.Ground(Rider.Pos.X, Rider.Pos.Y);
		const double Closing = -Rider.GroundUp().Dot(Rider.Vel);
		Now.Near = FMath::Clamp(1.4 - 4.0 * Above / FMath::Max(Closing, 1.0), 0.0, 1.0);
	}

	Now.Speed = Rider.Vel.Size();
	Now.Rise = Rider.Vel.Z;
	Now.Charge = Rider.Charge;
	Now.AirTime = Rider.AirTime;
	Now.bRest = Rider.bFinished;
	if (bSnap)
	{
		Pose.Snap(Now);
	}
	else
	{
		Pose.Step(Now, DeltaSeconds);
	}
	Placed = RiderPose::Solve(Pose.Now, Pose.Spin);
	for (int32 Index = 0; Index < Parts.Num(); ++Index)
	{
		const RiderPose::Placed& One = Placed[Index];
		Parts[Index]->SetRelativeLocationAndRotation(ToUnreal(One.Pos), FQuat(One.Rot.X, One.Rot.Y, One.Rot.Z, One.Rot.W).GetNormalized());
	}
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
		// The groove is as wide as the part of the board that touches the snow, so a drift makes it wide.
		const double Slip = SnowRibbon::SlipAngle(Rider.Heading, Rider.Vel);
		const double Angle = FMath::DegreesToRadians(Rider.Heading - Slip);
		const FVector2D Way(FMath::Cos(Angle), FMath::Sin(Angle));
		SnowRibbon::Contact Contact = SnowRibbon::BoardContact(Steer, FMath::DegreesToRadians(SnowRibbon::ShownSlip(Slip)), Rider.Impact);
		Contact.Tunnel = SnowRibbon::TunnelBelow(Rider);
		Snow->Ride(Now, Way, Contact, !bWasOnSnow || (Now - LastPress).Size() > 6.0);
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
		Up = ToUnreal(Rider.Up()).GetSafeNormal();
		Forward = ToUnreal(Rider.Forward()).GetSafeNormal();
		// A hard turn shows as a drift.
		if (Rider.Rail < 0)
		{
			const double Slip = SnowRibbon::SlipAngle(Rider.Heading, Rider.Vel);
			Forward = Forward.RotateAngleAxis(SnowRibbon::ShownSlip(Slip) - Slip, Up);
		}
	}
	const FQuat Wanted = FRotationMatrix::MakeFromXZ(Forward, Up).ToQuat();
	BaseRotation = bSnap ? Wanted : FMath::QInterpTo(BaseRotation, Wanted, DeltaSeconds, Rider.bAir ? 5.0f : 22.0f);

	// The rider spins around the body, and flips over the board direction at take-off.
	// So a front flip always goes forward, also during a spin. FRotator pitch is nose up.
	// In switch the body is turned by 180 degrees, so the turn on the snow continues without a jump.
	const FQuat Trick = FRotator(-Rider.Flip, 0.0, 0.0).Quaternion() * FRotator(0.0, Rider.Yaw + Rider.SlideYaw + (Rider.bSwitch ? 180.0 : 0.0), 0.0).Quaternion()
		* FRotator(0.0, 0.0, 90.0 * CrashView).Quaternion();
	const FQuat Rotation = BaseRotation * Trick;

	// Rotate around the middle of the body, not the feet.
	const FVector Middle(0.0, 0.0, FMath::Lerp(85.0, 20.0, CrashView));
	Sink = bSnap ? 0.0 : FMath::FInterpTo(Sink, Rider.bAir || Rider.Rail >= 0 ? 0.0 : 12.0, static_cast<double>(DeltaSeconds), 15.0);
	const FVector Location = ToUnreal(Rider.Pos) + BaseRotation.RotateVector(Middle) - Rotation.RotateVector(Middle)
		- FVector(0.0, 0.0, Sink);
	SetActorLocationAndRotation(Location, Rotation);
	UpdateCloth(DeltaSeconds, bSnap);
}

void ASnowRiderPawn::UpdateCloth(float DeltaSeconds, bool bSnap)
{
	if (SkinBones.IsEmpty() || !Skin->GetSkinnedAsset())
	{
		return;
	}
	const FQuat Turn = GetActorQuat();
	ClothWind::Input Air;
	Air.Pose = &Placed;
	Air.Rot = {Turn.X, Turn.Y, Turn.Z, Turn.W};
	Air.Middle = {0.0, 0.0, FMath::Lerp(0.85, 0.20, CrashView)}; // As in UpdateRider.
	Air.Vel = Rider.Vel;
	if (bSnap)
	{
		Cloth.Reset(Air);
	}
	else
	{
		Cloth.Step(Air, DeltaSeconds);
	}

	// ClothWind.h gives how each bone moves from its rest place. So the directions of the bones in the file have no effect.
	TArray<FTransform>& Local = Skin->BoneSpaceTransforms;
	if (Local.Num() != SkinBones.Num())
	{
		return;
	}
	const FReferenceSkeleton& Bones = Skin->GetSkinnedAsset()->GetRefSkeleton();
	for (int32 Index = 0; Index < SkinBones.Num(); ++Index)
	{
		if (SkinBones[Index] != INDEX_NONE)
		{
			const ClothWind::Move& Way = Cloth.Bones[static_cast<size_t>(SkinBones[Index])];
			SkinNow[Index] = SkinRest[Index] * FTransform(ToUnrealTurn(Way.Rot), ToUnreal(Way.Pos));
		}
		const int32 Parent = Bones.GetParentIndex(Index);
		Local[Index] = Parent == INDEX_NONE ? SkinNow[Index] : SkinNow[Index].GetRelativeTransform(SkinNow[Parent]);
	}
	Skin->RefreshBoneTransforms();

	for (UMaterialInstanceDynamic* Look : SkinLooks)
	{
		if (Look)
		{
			Look->SetScalarParameterValue(TEXT("RipplePhase"), static_cast<float>(Cloth.Phase));
			Look->SetScalarParameterValue(TEXT("RippleSize"), static_cast<float>(100.0 * ClothWind::RippleSize * Cloth.Strength));
			Look->SetScalarParameterValue(TEXT("InflateSize"), static_cast<float>(100.0 * ClothWind::InflateSize * Cloth.Inflate));
		}
	}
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
	const double High = FMath::Lerp(250.0, 130.0, static_cast<double>(TuckView));
	FVector Eye = Location - LookDirection * Back + FVector(0.0, 0.0, High);
	// Not in a giant trunk: the camera comes near at once, and goes back slowly.
	const RiderSim::Vec Behind{Eye.X / 100.0, Eye.Y / 100.0, Eye.Z / 100.0};
	const float Room = static_cast<float>(RiderSim::Slope::CameraRoom(Rider.Pos + RiderSim::Vec{0.0, 0.0, 1.0}, Behind));
	CameraReach = bSnap ? Room : FMath::Min(1.0f, FMath::FInterpTo(CameraReach, Room, DeltaSeconds, Room < CameraReach ? 25.0f : 2.5f));
	Eye = FMath::Lerp(Location + FVector(0.0, 0.0, 100.0), Eye, static_cast<double>(CameraReach));
	// Behind a rider who has left a tunnel, the camera is still in it.
	const int Inside = Rider.Tunnel >= 0 ? Rider.Tunnel : Rider.LastTunnel;
	const bool bInside = RiderSim::Slope::CameraInTunnel(Rider.Tunnel, Rider.LastTunnel, Eye.X / 100.0);
	const double Lowest = (RiderSim::Slope::GroundHeight(bInside ? Inside : -1, Eye.X / 100.0, Eye.Y / 100.0) + 0.9) * 100.0;
	Eye.Z = FMath::Max(Eye.Z, Lowest);
	// High enough to show the mountains and the sky. The rider is in the lower part of the picture.
	const double Ahead = FMath::Lerp(340.0, 250.0, static_cast<double>(TuckView));
	const FVector Target = Location + LookDirection * 500.0 + FVector(0.0, 0.0, Ahead);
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
	if (bInside)
	{
		// Never in the ice.
		RiderSim::Vec Held{Eye.X / 100.0, Eye.Y / 100.0, Eye.Z / 100.0};
		RiderSim::Slope::HoldCamera(Rider.Tunnel, Rider.LastTunnel, Held);
		Eye = FVector(Held.X, Held.Y, Held.Z) * 100.0;
	}
	Camera->SetWorldLocationAndRotation(Eye, View);

	// A wider view increases the sense of speed.
	const float WantedFov = static_cast<float>(FMath::GetMappedRangeValueClamped(FVector2D(60.0, 250.0), FVector2D(85.0, 105.0),
		Rider.SpeedKmh()) + 12.0 * TuckView + 14.0 * Rider.Kick + (Rider.bBoosting ? 6.0 : 0.0));
	Camera->SetFieldOfView(bSnap ? WantedFov : FMath::FInterpTo(Camera->FieldOfView, WantedFov, DeltaSeconds, Rider.Kick > 0.3 ? 12.0f : 5.0f));
}
