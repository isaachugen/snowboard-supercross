// Writes the ground beside one course for mountains.py: the centre line, and the coarse mountains of CourseData.h near it.
// c++ -std=c++20 -O2 -DNO_MOUNTAINS -ISource/SnowboardSupercross Scripts/terrain/far_dump.cpp
#include "CourseMesh.h"
#include <cstdio>
#include <cstdlib>

int main(int Count, char** Text)
{
	namespace Slope = RiderSim::Slope;
	if (Count < 2) return 1;
	Slope::Select(std::atoi(Text[1]));
	const Slope::Course& C = Slope::Active();
	const double EndX = CourseMesh::StartX + CourseMesh::BandCount() * CourseMesh::BandCells;
	std::printf("%.9g %.9g %.9g\n", C.Length(), EndX, C.CloudSea);
	for (int I = 0; I <= 2048; ++I)
	{
		const double X = -6400 + I * 10.0;
		std::printf("%.9g %.9g\n", Slope::Center(X), Slope::Height(X, Slope::Center(X)));
	}
	for (int I = 0; I <= 2048; ++I)
	{
		const double X = -6400 + I * 10.0;
		if (X < -800 || X > EndX + 800) continue;
		for (int J = -80; J <= 80; ++J) std::printf("%.7g ", Slope::FarHeight(*C.Land, X, Slope::Center(X) + J * 10.0));
		std::printf("\n");
	}
}
