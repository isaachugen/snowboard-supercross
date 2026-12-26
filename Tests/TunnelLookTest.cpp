// Tests the look of the ice tunnels: the meshes stay out of the way of a rider, and the groove, the landing ring and the light are in the tunnel.
#include "../Source/SnowboardSupercross/SnowFx.h"
#include "../Source/SnowboardSupercross/TunnelMesh.h"

#include <cstdio>
#include <string>

using namespace RiderSim;

static int Failures = 0;
static void Check(bool bGood, const std::string& What)
{
	if (bGood) return;
	if (++Failures <= 40) std::printf("  FAILED: %s\n", What.c_str());
}

static void CheckMesh(const CourseMesh::Mesh& M, const std::string& Name)
{
	Check(!M.Triangles.empty() && M.Triangles.size() % 3 == 0 && M.Normals.size() == M.Points.size() && M.Colors.size() == M.Points.size(), "a full mesh: " + Name);
	bool bGood = true;
	for (const int K : M.Triangles) bGood &= K >= 0 && K < static_cast<int>(M.Points.size());
	for (const Vec& P : M.Points) bGood &= std::isfinite(P.X + P.Y + P.Z);
	for (const Vec& N : M.Normals) bGood &= std::abs(N.Size() - 1) < 1e-3;
	for (const auto& C : M.Colors) bGood &= C.R >= 0 && C.G >= 0 && C.B >= 0 && C.A >= 0 && C.R <= 2 && C.G <= 2 && C.B <= 2 && C.A <= 1;
	Check(bGood, "correct numbers: " + Name);
}

int main()
{
	// A trial of narrow tunnels beside each other, on the course that has none.
	Slope::Select(0);
	Slope::Course& Trial = const_cast<Slope::Course&>(Slope::Active());
	Trial.Tunnels = {
		{.Name = "Trial A", .Mouth = 1130, .Exit = 1230, .Path = {{1130, -14}, {1230, -12}}, .Width = 7, .High = 5, .Flare = 0.1},
		{.Name = "Trial B", .Mouth = 1140, .Exit = 1220, .Path = {{1140, 8}, {1180, 11}, {1220, 9}}, .Width = 8.5, .High = 5.5, .Flare = 0.1}};
	Slope::PlanTunnels(Trial);
	for (int Course = 0; Course < static_cast<int>(Slope::All().size()); ++Course)
	{
		Slope::Select(Course);
		for (int Index = 0; Index < static_cast<int>(Slope::Active().Tunnels.size()); ++Index)
		{
			const Slope::Tunnel& T = Slope::ActiveTunnel(Index);
			const std::string Name = std::string(Slope::Active().Name) + " " + std::to_string(Index);
			const TunnelMesh::Parts P = TunnelMesh::Make(Index);
			CheckMesh(P.Cave, Name + " cave");
			CheckMesh(P.Beams, Name + " beams");
			CheckMesh(P.Ice, Name + " ice");
			CheckMesh(P.Snow, Name + " snow");
			Check(P.Cave.Triangles.size() + P.Ice.Triangles.size() + P.Snow.Triangles.size() < 3 * 90000, "not too many triangles: " + Name);

			// Nothing stands in the way. A rider is up to 2.2 m high, and icicles hang above that.
			int Cave = 0, Outside = 0, Line = 0;
			const auto InWay = [&T](const Vec& V, double Less) {
				if (V.X <= T.Mouth || V.X >= T.Exit) return false;
				const double A = std::abs(V.Y - Slope::TunnelMiddle(T, V.X)), Up = V.Z - Slope::TunnelFloor(T, V.X);
				return Up > 0.35 && Up < 2.3 && A < Slope::TunnelSpace(T, Up) - Less;
			};
			for (const Vec& V : P.Cave.Points) Cave += InWay(V, 0.6);
			for (const auto* M : {&P.Ice, &P.Snow})
				for (const Vec& V : M->Points)
				{
					Outside += InWay(V, 0.4);
					const double A = V.Y - Slope::TunnelMiddle(T, V.X), Side = A < 0 ? -1 : 1;
					if (T.Reach > 0 && V.X > T.Mouth - T.Before && V.X < T.Mouth - Slope::TunnelIn && std::abs(A) < Slope::BarrierWay(T, V.X, Side) - 0.3) Line += V.Z > Slope::Height(V.X, V.Y) + 0.4;
				}
			Check(Cave == 0, "the cave leaves the way free: " + Name + ", points " + std::to_string(Cave));
			Check(Outside == 0, "ice and snow leave the way free: " + Name + ", points " + std::to_string(Outside));
			Check(Line == 0, "the ice wall leaves the way free: " + Name + ", points " + std::to_string(Line));

			// The ice face at the exit has no gap: seen from the front, a triangle covers each place around the opening.
			int Open = 0;
			const double Half = T.Width / 2, Floor = Slope::TunnelFloor(T, T.Exit), Center = Slope::TunnelMiddle(T, T.Exit);
			for (double A = -Half - 1.5; A <= Half + 1.5; A += 0.137)
				for (double Up = -3; Up < T.High + 1; Up += 0.21)
				{
					const double Y = Center + A, Z = Floor + Up;
					const bool bOpening = std::abs(A) < Half + 0.05 && Up < Slope::TunnelRoof(T, std::min(std::abs(A), Half)) + 0.1 && Up > Slope::TunnelRise(T, T.Exit, A) - 0.3;
					if (bOpening || Z < Slope::Height(T.Exit + 1.2, Y) + 0.1 || Z > Slope::Height(T.Exit - 0.1, Y) - 0.3) continue;
					bool bCovered = false;
					for (const auto* M : {&P.Ice, &P.Snow})
						for (size_t K = 0; K < M->Triangles.size() && !bCovered; K += 3)
						{
							const Vec &V0 = M->Points[static_cast<size_t>(M->Triangles[K])], &V1 = M->Points[static_cast<size_t>(M->Triangles[K + 1])], &V2 = M->Points[static_cast<size_t>(M->Triangles[K + 2])];
							if (std::abs(V0.X - T.Exit) > 3) continue;
							const auto Edge = [&](const Vec& U, const Vec& V) { return (V.Y - U.Y) * (Z - U.Z) - (V.Z - U.Z) * (Y - U.Y); };
							const double E0 = Edge(V0, V1), E1 = Edge(V1, V2), E2 = Edge(V2, V0);
							bCovered = (E0 >= 0 && E1 >= 0 && E2 >= 0) || (E0 <= 0 && E1 <= 0 && E2 <= 0);
						}
					Open += !bCovered;
				}
			Check(Open == 0, "no gap in the face at the exit: " + Name + ", places " + std::to_string(Open));

			for (double Part = 0.1; Part < 0.95; Part += 0.1)
			{
				const double X = T.Mouth + Part * (T.Exit - T.Mouth);
				const Vec Middle = TunnelMesh::Place(T, X, 0, 0);
				// Never black, and never as white as the sun on snow everywhere.
				const TunnelMesh::Tone L = TunnelMesh::Arrives(TunnelMesh::PlanOf(Index), Middle, {0, 0, 1});
				Check(L.B > 0.05 && L.R < 3 && L.G < 3, "light on the floor: " + Name);

				// The landing ring is on the floor of the tunnel.
				Rider R;
				R.Tunnel = Index;
				R.bAir = true;
				R.Pos = Middle + Vec{0, 0, 1.2};
				R.Vel = {14, 0, 0};
				Vec Place;
				double Seconds = 0;
				int Below = -2;
				const bool bFound = SnowFx::System::FindLanding(R, Place, Seconds, &Below);
				Check(bFound, "a landing place: " + Name);
				if (Place.X < T.Exit) Check(Below == Index && std::abs(Place.Z - Slope::GroundHeight(Index, Place.X, Place.Y)) < 0.01, "the landing place is in the tunnel: " + Name);
				else Check(Below == -1, "the landing place is after the tunnel: " + Name);

				// The groove lies on the visible floor.
				SnowRibbon::Row Row;
				Row.X = X;
				Row.Y = Middle.Y;
				Row.DX = 1;
				Row.DY = 0;
				Row.Half = 0.14;
				Row.Depth = 0.12;
				Row.Lift = 0;
				Row.Tunnel = Index;
				const auto Points = SnowRibbon::MakePoints(Row);
				for (const Vec& V : Points.At)
				{
					const double Up = V.Z - Slope::GroundHeight(Index, V.X, V.Y);
					Check(Up < 0.1 && Up > -0.35, "the groove is on the floor: " + Name + ", " + std::to_string(Up));
				}
			}
		}
	}
	Slope::Select(0);
	if (Failures) { std::printf("%d tunnel look checks FAILED\n", Failures); return 1; }
	std::printf("All tunnel look checks passed.\n");
	return 0;
}
