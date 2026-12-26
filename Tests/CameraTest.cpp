// Tests the soft camera movement.
#include "../Source/SnowboardSupercross/CameraMove.h"

#include <cstdio>

static int Failed = 0;
#define CHECK(X) do { if (!(X)) { ++Failed; std::printf("FAIL line %d: %s\n", __LINE__, #X); } } while (0)

int main()
{
	using RiderSim::CameraMove;
	double MaxSide = 0, MaxAngle = 0, MaxStep = 0;
	for (const double Hz : {15.0, 60.0, 120.0})
	{
		CameraMove M;
		double Last = 0;
		for (int I = 0; I < static_cast<int>(120 * Hz); ++I)
		{
			M.Step(40, 0, 0, false, 1 / Hz);
			MaxSide = std::max({MaxSide, std::abs(M.Side), std::abs(M.Up)});
			MaxAngle = std::max({MaxAngle, std::abs(M.Pitch), std::abs(M.Yaw), std::abs(M.Roll)});
			if (I > 0) MaxStep = std::max(MaxStep, std::abs(M.Yaw - Last) * Hz);
			Last = M.Yaw;
		}
	}
	std::printf("camera drift: %.2f m, %.2f degrees, %.2f degrees per second\n", MaxSide, MaxAngle, MaxStep);
	CHECK(MaxSide > 0.05 && MaxSide < 0.2 && MaxAngle > 0.2 && MaxAngle < 0.8 && MaxStep < 1.5);

	// It leans into a turn, to each side.
	CameraMove Right, Left;
	for (int I = 0; I < 240; ++I) { Right.Step(40, 25, 0, false, 1 / 120.0); Left.Step(40, -25, 0, false, 1 / 120.0); }
	CHECK(Right.Roll > 2 && Left.Roll < -2);

	// The strongest landing moves it down, and it comes back. A low frame rate and a long stop are safe.
	for (const double Hz : {0.5, 10.0, 120.0})
	{
		CameraMove M, Calm;
		double Impact = 1, Low = 0;
		for (int I = 0; I < static_cast<int>(4 * Hz) + 40; ++I)
		{
			M.Step(60, 0, Impact, false, 1 / Hz);
			Calm.Step(60, 0, 0, false, 1 / Hz);
			Impact *= std::exp(-5.0 / Hz);
			Low = std::min(Low, M.Up - Calm.Up);
		}
		std::printf("landing at %.1f fps: %.2f m down, then %.3f\n", Hz, Low, M.Up - Calm.Up);
		CHECK(Low < -0.1 && Low > -0.6 && std::abs(M.Up - Calm.Up) < 0.03);
	}
	std::printf(Failed ? "%d camera tests FAILED\n" : "All camera tests passed\n", Failed);
	return Failed ? 1 : 0;
}
