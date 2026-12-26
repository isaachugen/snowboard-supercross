#pragma once

// The far mountains of one course: a mesh with small triangles where a player can see them, and large ones everywhere else.
// Plain C++ with no Unreal types. Units: metres. Scripts/terrain/mountains.py makes the data (MountainData.h).
//
// The mesh starts with two triangles that cover a square map. Each triangle can split in the middle of its longest side,
// and so on. The data has one bit for each triangle ("does it split?") and one height for each new point. Two neighbours
// always split their common side together, so the mesh has no gaps.
// The map has the columns of the course: Off is the distance from the centre line, and its bends fade in the distance.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

namespace RiderSim
{
namespace Slope
{
	/** Text made by mountains.py. HoleEnd: X where the mesh continues after the course. */
	struct MountainText { double HoleEnd; const char* Splits; const char* Heights; };

	class Mountains
	{
	public:
		static constexpr int Cells = 2048;
		static constexpr double Cell = 10.0, X0 = -6400.0, Off0 = -10240.0;
		static constexpr double Hole = 160.0;      // The other meshes cover the course and this distance around it.
		static constexpr double Unit = 0.25;       // Metres for one step of a stored height.

		struct Point { int I, J, Height; };        // Place on the map, and height in units.
		struct Triangle { int A, B, C; };          // Points. The upper side is visible. Triangles in the hole are not in the list.

		std::vector<Point> Points;
		std::vector<Triangle> Triangles;
		double HoleEnd = 0;

		explicit Mountains(const MountainText& Text) : HoleEnd(Text.HoleEnd)
		{
			Reader In{Text.Splits, Text.Heights};
			std::vector<int> Known(static_cast<size_t>(Side) * static_cast<size_t>(Side), -1);
			for (const int I : {0, Cells})
			{
				for (const int J : {0, Cells})
				{
					Known[Index(I, J)] = static_cast<int>(Points.size());
					Points.push_back({I, J, In.Height()});
				}
			}
			for (int Half = 0; Half < 2; ++Half)
			{
				const Triangle Root = RootOf(Half);
				Roots[Half] = static_cast<int>(Nodes.size());
				Read(In, Known, Root);
			}
		}

		double X(const Point& P) const { return X0 + P.I * Cell; }
		double Off(const Point& P) const { return Off0 + P.J * Cell; }
		double Z(const Point& P) const { return P.Height * Unit; }

		/** Metres outside the hole for the course. Less than 0: inside. */
		double Outside(double AtX, double AtOff) const
		{
			return std::max({std::abs(AtOff) - Hole, -Hole - AtX, AtX - HoleEnd});
		}

		/** Moves the border of the hole to the ground beside the course, if that ground is newer than the mountains. */
		template <typename Function> void Fit(const Function& Ground)
		{
			constexpr double Reach = 160;
			std::vector<Point> Moved = Points;
			for (Point& P : Moved)
			{
				const double AtX = X(P), AtOff = Off(P), Away = Outside(AtX, AtOff);
				if (Away < -Reach || Away > Reach) continue;
				const double EdgeX = std::clamp(AtX, -Hole, HoleEnd), EdgeOff = std::clamp(AtOff, -Hole, Hole);
				const double T = std::clamp(std::abs(Away) / Reach, 0.0, 1.0), Part = 1 - T * T * (3 - 2 * T);
				P.Height += static_cast<int>(std::lround((Ground(EdgeX, EdgeOff) - Height(EdgeX, EdgeOff)) * Part / Unit));
			}
			Points = std::move(Moved);
		}

		/** Height of the mesh. Also works in the hole, but only near its border. */
		double Height(double AtX, double AtOff) const
		{
			const double I = std::clamp((AtX - X0) / Cell, 0.0, static_cast<double>(Cells)), J = std::clamp((AtOff - Off0) / Cell, 0.0, static_cast<double>(Cells));
			const int Half = I >= J ? 0 : 1;
			Triangle T = RootOf(Half);
			size_t Now = static_cast<size_t>(Roots[Half]);
			while (Nodes[Now].Middle >= 0)
			{
				const int M = Nodes[Now].Middle;
				const Point &A = At(T.A), &B = At(T.B), &Mid = At(M);
				if ((I - Mid.I) * (A.I - B.I) + (J - Mid.J) * (A.J - B.J) >= 0)
				{
					T = {T.C, T.A, M};
					++Now;
				}
				else
				{
					T = {T.B, T.C, M};
					Now = static_cast<size_t>(Nodes[Now].Second);
				}
			}
			const Point &A = At(T.A), &B = At(T.B), &C = At(T.C);
			const double D = static_cast<double>(B.J - C.J) * (A.I - C.I) + static_cast<double>(C.I - B.I) * (A.J - C.J);
			const double U = ((B.J - C.J) * (I - C.I) + (C.I - B.I) * (J - C.J)) / D;
			const double V = ((C.J - A.J) * (I - C.I) + (A.I - C.I) * (J - C.J)) / D;
			return (U * A.Height + V * B.Height + (1 - U - V) * C.Height) * Unit;
		}

		/**
		 * Place in the pictures of the mountains, 0 to 1. Near the course, the pictures have more points for each metre.
		 * Straight lines between the values for each 640 m. mountains.py has the same tables.
		 */
		static double PictureX(double AtX) { return Picture(AtX - X0, true); }
		static double PictureY(double AtY) { return Picture(AtY - Off0, false); }

	private:
		static constexpr int Side = Cells + 1;
		struct Node { int Middle, Second; };       // The point in the middle of the longest side, and the second of the two parts. -1: not split.
		std::vector<Node> Nodes;
		int Roots[2] = {0, 0};

		struct Reader
		{
			const char* Splits;
			const char* Heights;
			unsigned Bits = 0;
			int Left = 0;

			static unsigned Value(char C)
			{
				return static_cast<unsigned>(C >= 'a' ? C - 'a' + 26 : C >= 'A' ? C - 'A' : C >= '0' ? C - '0' + 52 : C == '+' ? 62 : 63);
			}
			bool Split()
			{
				if (Left == 0)
				{
					Bits = Value(*Splits++);
					Left = 6;
				}
				--Left;
				return (Bits >> Left & 1u) != 0;
			}
			int Height()
			{
				unsigned Raw = 0;
				for (int Shift = 0; ; Shift += 5)
				{
					const unsigned Part = Value(*Heights++);
					Raw |= (Part & 31u) << Shift;
					if (Part < 32u) break;
				}
				return (Raw & 1u) ? -static_cast<int>(Raw >> 1) - 1 : static_cast<int>(Raw >> 1);
			}
		};

		static size_t Index(int I, int J) { return static_cast<size_t>(I) * static_cast<size_t>(Side) + static_cast<size_t>(J); }
		const Point& At(int K) const { return Points[static_cast<size_t>(K)]; }
		/** The corners have the numbers 0 = (0, 0), 1 = (0, N), 2 = (N, 0), 3 = (N, N). C is the corner with the right angle. */
		static Triangle RootOf(int Half) { return Half == 0 ? Triangle{0, 3, 2} : Triangle{3, 0, 1}; }

		void Read(Reader& In, std::vector<int>& Known, const Triangle& T)
		{
			const Point A = At(T.A), B = At(T.B), C = At(T.C);
			const size_t Mine = Nodes.size();
			Nodes.push_back({-1, -1});
			const bool bSmallest = ((A.I + B.I) & 1) != 0 || ((A.J + B.J) & 1) != 0;
			if (bSmallest || !In.Split())
			{
				const double MiddleI = (A.I + B.I + C.I) / 3.0, MiddleJ = (A.J + B.J + C.J) / 3.0;
				if (Outside(X0 + MiddleI * Cell, Off0 + MiddleJ * Cell) > 0) Triangles.push_back(T);
				return;
			}
			const int I = (A.I + B.I) / 2, J = (A.J + B.J) / 2;
			int& Slot = Known[Index(I, J)];
			if (Slot < 0)
			{
				const int Sum = A.Height + B.Height;
				Slot = static_cast<int>(Points.size());
				Points.push_back({I, J, (Sum - (Sum & 1)) / 2 + In.Height()});
			}
			const int M = Slot;
			Nodes[Mine].Middle = M;
			Read(In, Known, {T.C, T.A, M});
			Nodes[Mine].Second = static_cast<int>(Nodes.size());
			Read(In, Known, {T.B, T.C, M});
		}

		static double Picture(double Away, bool bAlong)
		{
			// Points of the picture for each 640 m. The sum is 2048.
			static constexpr int Along[32] = {
				13, 14, 16, 19, 22, 27, 36, 52, 93, 155, 155, 155, 155, 155, 155, 155,
				155, 113, 73, 54, 43, 36, 30, 27, 24, 21, 19, 18, 16, 15, 14, 13};
			static constexpr int Across[32] = {
				22, 24, 26, 27, 30, 32, 35, 39, 44, 49, 57, 67, 82, 105, 146, 239,
				239, 146, 105, 82, 67, 57, 49, 44, 39, 35, 32, 30, 27, 26, 24, 22};
			const int* Size = bAlong ? Along : Across;
			const double T = std::clamp(Away / 640.0, 0.0, 32.0);
			const int Whole = std::min(static_cast<int>(T), 31);
			int Before = 0;
			for (int K = 0; K < Whole; ++K) Before += Size[K];
			return (Before + (T - Whole) * Size[Whole]) / 2048.0;
		}
	};
}
}
