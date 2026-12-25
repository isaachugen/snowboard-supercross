#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "RiderInput.h"
#include "RiderSim.h"
#include "SnowRiderPawn.generated.h"

class UCameraComponent;
class UStaticMeshComponent;

/** Milestone 1: a placeholder rider made of boxes. RiderSim.h does all movement. */
UCLASS()
class ASnowRiderPawn : public APawn
{
	GENERATED_BODY()

public:
	ASnowRiderPawn();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	const RiderSim::Rider& GetRider() const { return Rider; }
	void SetStartOffset(double Metres);

private:
	void Restart();
	void UpdateView(float DeltaSeconds, bool bSnap);

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Base;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Board;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Body;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UCameraComponent> Camera;

	RiderSim::Rider Rider;
	ERiderLayout Layout = ERiderLayout::Modern;
	double StartOffset = 0.0;
	double TimeLeft = 0.0;
	FVector LookDirection = FVector::ForwardVector;
};
