// Writes a part of the real land beside a course, for render_sheets.py: x, y, z, normal, colour and rock amount.
//   ./dump <course> <x> <side in metres from the middle> <size in metres> <step in metres> > file
#include "../Source/SnowboardSupercross/CourseMesh.h"

#include <cstdio>
#include <cstdlib>

int main(int Count, char** Text)
{
	if (Count < 6) return 1;
	namespace Slope = RiderSim::Slope;
	Slope::Select(std::atoi(Text[1]));
	const double X0 = std::atof(Text[2]), Side = std::atof(Text[3]), Size = std::atof(Text[4]), Step = std::atof(Text[5]);
	const int Cells = static_cast<int>(Size / Step);
	const double Y0 = Slope::Center(X0) + Side;
	std::fwrite(&Cells, 4, 1, stdout);
	for (int Row = 0; Row <= Cells; ++Row)
	{
		for (int Column = 0; Column <= Cells; ++Column)
		{
			const double X = X0 + Row * Step, Y = Y0 + Column * Step;
			const RiderSim::Vec N = Slope::Normal(X, Y);
			const CourseMesh::Color C = CourseMesh::SnowColor(X, Y, N);
			const float Out[] = {float(X), float(Y), float(Slope::Height(X, Y)), float(N.X), float(N.Y), float(N.Z), C.R, C.G, C.B, C.A};
			std::fwrite(Out, 4, 10, stdout);
		}
	}
}
