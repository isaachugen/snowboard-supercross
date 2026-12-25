#pragma once

#include "CoreMinimal.h"
#include "CameraMove.h"
#include "DebugMenu.h"
#include "GameFramework/Pawn.h"
#include "RiderInput.h"
#include "RiderSim.h"
#include "SnowRiderPawn.generated.h"

class UCameraComponent;
class ASnowField;
class UStaticMeshComponent;

/** Milestone 1: a placeholder rider made of boxes. RiderSim.h does all movement. */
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
	void Restart();

	bool bShowStats = false;

private:
	void BuildMenu();
	void MoveAlongCourse(double Metres);
	void UpdateRider(float DeltaSeconds, bool bSnap);
	void UpdateCamera(float DeltaSeconds, bool bSnap);
	void ChangeCameraMotion(int32 Direction);
	void PressSnow(double Steer);

	/** Camera shake strength. 0 = off. Set this in Config/DefaultGame.ini. */
	UPROPERTY(Config)
	float CameraShake = 1.0f;

	/** Soft camera movement: drift, lean in turns, dip at landings. 0 = off. */
	UPROPERTY(Config)
	float CameraMotion = 1.0f;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Base;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Board;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Body;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UCameraComponent> Camera;

	RiderSim::Rider Rider;
	FDebugMenu Menu;
	double GameSpeed = 1.0;
	bool bFreeBoost = false;
	ERiderLayout Layout = ERiderLayout::Modern;
	double StartOffset = 0.0;
	double TimeLeft = 0.0;
	FVector LookDirection = FVector::ForwardVector;
	FQuat BaseRotation = FQuat::Identity;
	double Sink = 0.0;
	float TuckView = 0.0f;
	RiderSim::CameraMove Motion;
	double LastTravelAngle = 0.0;
	bool bWasOnSnow = false;
	FVector2D LastPress = FVector2D::ZeroVector;
	TWeakObjectPtr<ASnowField> Snow;
};
