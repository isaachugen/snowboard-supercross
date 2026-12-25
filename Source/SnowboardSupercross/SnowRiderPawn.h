#pragma once

#include "CoreMinimal.h"
#include "DebugMenu.h"
#include "GameFramework/Pawn.h"
#include "RiderInput.h"
#include "RiderPose.h"
#include "RiderSim.h"
#include "SnowRiderPawn.generated.h"

class UCameraComponent;
class ASnowField;
class UStaticMeshComponent;

/** The rider that the player sees. RiderSim.h does all movement and RiderPose.h gives the body pose. */
UCLASS(Config = Game)
class ASnowRiderPawn : public APawn
{
	GENERATED_BODY()

public:
	ASnowRiderPawn();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	const RiderSim::Rider& GetRider() const { return Rider; }
	const FDebugMenu& GetMenu() const { return Menu; }
	void SetStartOffset(double Metres);
	/** Name of the grab that the rider does now, or empty text. */
	FString GetGrabName() const;
	void Restart();

	bool bShowStats = false;

private:
	void BuildMenu();
	void MoveAlongCourse(double Metres);
	void UpdateRider(float DeltaSeconds, bool bSnap);
	void UpdateCamera(float DeltaSeconds, bool bSnap);
	void PressSnow(double Steer);
	void LoadModels();
	void UpdateGrab(const FRiderInput& Input, float DeltaSeconds);
	void UpdateBody(const FRiderInput& Input, float DeltaSeconds, bool bSnap);

	/** Camera shake strength. 0 = off. Set this in Config/DefaultGame.ini. */
	UPROPERTY(Config)
	float CameraShake = 1.0f;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Base;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Board;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Body;

	/** Body parts in the order of RiderPose::Part. Empty if a model is missing: then the boxes show. */
	UPROPERTY(VisibleAnywhere)
	TArray<TObjectPtr<UStaticMeshComponent>> Parts;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UCameraComponent> Camera;

	RiderSim::Rider Rider;
	FDebugMenu Menu;
	double GameSpeed = 1.0;
	bool bFreeBoost = false;
	ERiderLayout Layout = ERiderLayout::Modern;
	bool bHasModels = false;
	RiderPose::Mover Pose;
	RiderPose::GrabChooser GrabChoice;
	double GrabTweak = 0.0;
	double PoseTime = 0.0;
	double CrashView = 0.0;  // 0 = upright, 1 = on the side.
	bool bSwitch = false;    // The tail is in front after a half turn.
	double StartOffset = 0.0;
	double TimeLeft = 0.0;
	FVector LookDirection = FVector::ForwardVector;
	FQuat BaseRotation = FQuat::Identity;
	double Sink = 0.0;
	float TuckView = 0.0f;
	bool bWasOnSnow = false;
	FVector2D LastPress = FVector2D::ZeroVector;
	TWeakObjectPtr<ASnowField> Snow;
};
