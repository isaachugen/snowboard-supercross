#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "RiderInput.h"
#include "TestRiderPawn.generated.h"

class UCameraComponent;
class UStaticMeshComponent;

/** Milestone 0 only: a box that shows that each gamepad controls its own player. */
UCLASS()
class ATestRiderPawn : public APawn
{
	GENERATED_BODY()

public:
	ATestRiderPawn();
	virtual void Tick(float DeltaSeconds) override;

	const FRiderInput& GetRiderInput() const { return Input; }
	ERiderLayout GetLayout() const { return Layout; }
	bool HasSeenGamepad() const { return bSeenGamepad; }

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Base;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Box;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UCameraComponent> Camera;

	FRiderInput Input;
	ERiderLayout Layout = ERiderLayout::Modern;
	double VerticalSpeed = 0.0;
	bool bWasCrouched = false;
	bool bSeenGamepad = false;
};
