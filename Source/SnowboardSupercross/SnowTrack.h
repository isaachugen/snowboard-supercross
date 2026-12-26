#pragma once

// Pressed snow. Plain C++ with no Unreal types, tested by Tests/run.sh. Units: metres.

#include <algorithm>
#include <cmath>
#include <vector>

namespace SnowTrack
{
constexpr double TileSize = 5.0;
constexpr int Cells = 60; // 8.3 cm between points. A multiple of the 5 coarse cells of a tile, and even.
constexpr double CellSize = TileSize / Cells;
constexpr int Points = Cells + 1;

/** One square of fine snow. Press is how far the snow is pushed down. Berm is snow pushed up at the side. */
struct Tile
{
	double X0 = 0, Y0 = 0;
	std::vector<float> Press = std::vector<float>(Points * Points, 0.f);
	std::vector<float> Berm = std::vector<float>(Points * Points, 0.f);

	// A deeper groove has a wider wall. The wall is not steeper than about 30 degrees: with a low sun, a steeper wall
	// throws a small hard shadow, and the edge of that shadow shows the points of the mesh.
	static double WallWidth(double Depth) { return 0.06 + 2.4 * Depth; }
	static double BankWidth(double Depth) { return 0.45 + 0.5 * Depth; }
	/** How far a groove changes the snow, from its middle line. */
	static double ReachOf(double HalfWidth, double Depth) { return HalfWidth + WallWidth(Depth) + BankWidth(Depth); }

	/** 0 at both ends, 1 in the middle, without a sharp bend at the ends. */
	static double Round(double T) { const double S = std::sin(3.14159265 * T); return S * S; }

	static int Index(int I, int J) { return I * Points + J; }

	/** Change of the snow height at a point. Negative = pressed down. */
	double Offset(int I, int J) const
	{
		const int K = Index(std::clamp(I, 0, Cells), std::clamp(J, 0, Cells));
		const double Left = std::max(0.0, 1.0 - Press[K] / 0.10); // An older bank goes away softly below a new groove.
		return Berm[K] * Left * Left - Press[K];
	}

	/** Presses a groove along a line. Returns true if the snow changed. */
	bool Stamp(double AX, double AY, double BX, double BY, double HalfWidth, double Depth)
	{
		const double Wall = WallWidth(Depth), Side = BankWidth(Depth), Reach = ReachOf(HalfWidth, Depth);
		const auto Low = [](double V) { return std::clamp(static_cast<int>(std::floor(V / CellSize)), 0, Cells); };
		const auto High = [](double V) { return std::clamp(static_cast<int>(std::ceil(V / CellSize)), 0, Cells); };
		if (std::max(AX, BX) + Reach < X0 || std::min(AX, BX) - Reach > X0 + TileSize) return false;
		if (std::max(AY, BY) + Reach < Y0 || std::min(AY, BY) - Reach > Y0 + TileSize) return false;

		const double DX = BX - AX, DY = BY - AY, L2 = DX * DX + DY * DY;
		bool bChanged = false;
		for (int I = Low(std::min(AX, BX) - Reach - X0); I <= High(std::max(AX, BX) + Reach - X0); ++I)
		{
			for (int J = Low(std::min(AY, BY) - Reach - Y0); J <= High(std::max(AY, BY) + Reach - Y0); ++J)
			{
				const double PX = X0 + I * CellSize - AX, PY = Y0 + J * CellSize - AY;
				const double S = L2 > 0 ? std::clamp((PX * DX + PY * DY) / L2, 0.0, 1.0) : 0.0;
				const double D = std::hypot(PX - S * DX, PY - S * DY);
				float& P = Press[Index(I, J)];
				float& B = Berm[Index(I, J)];
				if (D < HalfWidth + Wall)
				{
					const double T = std::clamp((HalfWidth + Wall - D) / Wall, 0.0, 1.0);
					const float New = static_cast<float>(Depth * T * T * (3 - 2 * T));
					if (New > P) { P = New; bChanged = true; }
				}
				else if (D < Reach)
				{
					const double T = (D - HalfWidth - Wall) / Side;
					const float New = static_cast<float>(Depth * 0.28 * Round(T));
					if (New > B) { B = New; bChanged = true; }
				}
			}
		}
		return bChanged;
	}
};
}
