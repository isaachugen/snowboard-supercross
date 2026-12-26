#pragma once

// Fine squares of snow. Plain C++ with no Unreal types, tested by Tests/run.sh. Units: metres.
// SnowRibbon.h makes the groove that the player sees. A fine square only makes room below it.

#include <algorithm>
#include <cmath>
#include <vector>

namespace SnowTrack
{
constexpr double TileSize = 5.0;
constexpr int Cells = 60; // 8.3 cm between points. A multiple of the 5 coarse cells of a tile, and even.
constexpr double CellSize = TileSize / Cells;
constexpr int Points = Cells + 1;

struct Tile
{
	double X0 = 0, Y0 = 0;
	std::vector<float> Cut = std::vector<float>(Points * Points, 0.f); // How far each point is below the snow.

	static int Index(int I, int J) { return I * Points + J; }

	/** Lowers the points beside a straight part of the path, not the points in front of it or behind it. Returns true if a point changed. */
	bool Lower(double AX, double AY, double BX, double BY, double HalfWidth, double Depth)
	{
		constexpr double More = 0.05; // Closes the small gap on the outer side of a turn.
		const double Reach = HalfWidth + More;
		if (std::max(AX, BX) + Reach < X0 || std::min(AX, BX) - Reach > X0 + TileSize) return false;
		if (std::max(AY, BY) + Reach < Y0 || std::min(AY, BY) - Reach > Y0 + TileSize) return false;
		const double Long = std::hypot(BX - AX, BY - AY);
		if (Long < 1e-6) return false;
		const double DX = (BX - AX) / Long, DY = (BY - AY) / Long;
		const auto Low = [](double V) { return std::clamp(static_cast<int>(std::floor(V / CellSize)), 0, Cells); };
		const auto High = [](double V) { return std::clamp(static_cast<int>(std::ceil(V / CellSize)), 0, Cells); };
		bool bChanged = false;
		for (int I = Low(std::min(AX, BX) - Reach - X0); I <= High(std::max(AX, BX) + Reach - X0); ++I)
		{
			for (int J = Low(std::min(AY, BY) - Reach - Y0); J <= High(std::max(AY, BY) + Reach - Y0); ++J)
			{
				const double PX = X0 + I * CellSize - AX, PY = Y0 + J * CellSize - AY;
				const double S = PX * DX + PY * DY;
				float& C = Cut[static_cast<size_t>(Index(I, J))];
				if (S < -More || S > Long + More || std::abs(PY * DX - PX * DY) > HalfWidth || C >= static_cast<float>(Depth)) continue;
				C = static_cast<float>(Depth);
				bChanged = true;
			}
		}
		return bChanged;
	}
};
}
