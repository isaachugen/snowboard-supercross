// Draws the courses without Unreal, from the same points and triangles as the game.
// Usage: Tests/draw.sh FOLDER. It writes one top view and several rider views of each course as .ppm files.

#include "../Source/SnowboardSupercross/CourseMesh.h"
#include "../Source/SnowboardSupercross/RiderSim.h"

#include <cstdio>
#include <string>

using namespace RiderSim;
using CourseMesh::Color;

namespace
{
struct Light { double Height, From; Color Power; Color Haze; };
// The same sun directions as in CourseSky.cpp. The colours are only an estimate.
const Light Lights[] = {{35, 60, {1.0f, 0.95f, 0.88f}, {0.50f, 0.62f, 0.80f}}, {24, 55, {1.25f, 1.08f, 0.88f}, {0.52f, 0.60f, 0.73f}},
	{38, -40, {0.98f, 1.0f, 1.03f}, {0.45f, 0.62f, 0.83f}}, {16, 70, {1.55f, 1.15f, 0.80f}, {0.60f, 0.56f, 0.63f}}, {35, 60, {1.0f, 0.95f, 0.88f}, {0.50f, 0.62f, 0.80f}}};
const Light& Now() { return Lights[Slope::Selected()]; }
Vec ToSun()
{
	const double H = Now().Height * Rad, F = Now().From * Rad;
	return {std::cos(H) * std::cos(F), std::cos(H) * std::sin(F), std::sin(H)};
}

struct Picture
{
	int W, H;
	std::vector<Color> P;
	std::vector<float> Depth;
	Picture(int InW, int InH) : W(InW), H(InH), P(static_cast<size_t>(W * H)), Depth(static_cast<size_t>(W * H), 1e30f) {}

	void Dot(int X, int Y, const Color& C) { if (X >= 0 && Y >= 0 && X < W && Y < H) P[static_cast<size_t>(Y * W + X)] = C; }

	/** Writes the picture at half size, for smooth edges. */
	void Save(const std::string& Path) const
	{
		std::FILE* F = std::fopen(Path.c_str(), "wb");
		if (!F) return;
		std::fprintf(F, "P6 %d %d 255\n", W / 2, H / 2);
		for (int Y = 0; Y + 1 < H; Y += 2)
			for (int X = 0; X + 1 < W; X += 2)
			{
				double S[3] = {};
				for (const int K : {Y * W + X, Y * W + X + 1, (Y + 1) * W + X, (Y + 1) * W + X + 1})
				{
					const Color& C = P[static_cast<size_t>(K)];
					S[0] += C.R; S[1] += C.G; S[2] += C.B;
				}
				for (const double V : S) std::fputc(static_cast<int>(255 * std::pow(std::clamp(V / 4, 0.0, 1.0), 1 / 2.2)), F);
			}
		std::fclose(F);
	}
};

Color Lit(const Color& Base, const Vec& N)
{
	const Vec Sun = ToSun();
	const double L = std::max(0.0, N.Dot(Sun));
	if (Base.A > 0)
	{
		// The same mix as the snow material: grey rock where alpha is 1.
		const float A = Base.A, S = 1 - A;
		return Lit({Base.R * S + 0.15f * A, Base.G * S + 0.14f * A, Base.B * S + 0.145f * A, 0.f}, N);
	}
	const Color& P = Now().Power;
	return {static_cast<float>(Base.R * (0.23 + 0.95 * L * P.R)), static_cast<float>(Base.G * (0.29 + 0.95 * L * P.G)), static_cast<float>(Base.B * (0.42 + 0.95 * L * P.B)), 0.f};
}

struct Camera
{
	Picture& Out;
	Vec Eye, F, R, U;
	double Scale;
	Color Haze = Now().Haze;

	Camera(Picture& InOut, const Vec& InEye, const Vec& Look, double Fov) : Out(InOut), Eye(InEye), F(Look.Unit())
	{
		R = Vec{-F.Y, F.X, 0}.Unit();
		U = Vec{F.Y * R.Z - F.Z * R.Y, F.Z * R.X - F.X * R.Z, F.X * R.Y - F.Y * R.X} * -1.0;
		if (U.Z < 0) U = U * -1.0;
		Scale = Out.W / 2.0 / std::tan(Fov * Rad / 2);
		for (int Y = 0; Y < Out.H; ++Y)
		{
			const float T = static_cast<float>(std::clamp(0.75 - 1.1 * Y / Out.H, 0.0, 1.0));
			for (int X = 0; X < Out.W; ++X) Out.Dot(X, Y, {Haze.R - 0.38f * T, Haze.G - 0.34f * T, Haze.B - 0.22f * T, 0.f});
		}
	}

	struct Corner { Vec P; Color C; };

	void Triangle(const Corner& A, const Corner& B, const Corner& C)
	{
		constexpr double Near = 0.3;
		std::vector<Corner> In;
		const Corner* All[3] = {&A, &B, &C};
		Corner V[3];
		for (int I = 0; I < 3; ++I)
		{
			const Vec D = All[I]->P - Eye;
			V[I] = {{D.Dot(R), D.Dot(U), D.Dot(F)}, All[I]->C};
		}
		for (int I = 0; I < 3; ++I)
		{
			const Corner &P = V[I], &Q = V[(I + 1) % 3];
			if (P.P.Z > Near) In.push_back(P);
			if ((P.P.Z > Near) != (Q.P.Z > Near))
			{
				const float T = static_cast<float>((Near - P.P.Z) / (Q.P.Z - P.P.Z));
				In.push_back({P.P + (Q.P - P.P) * T, {P.C.R + (Q.C.R - P.C.R) * T, P.C.G + (Q.C.G - P.C.G) * T, P.C.B + (Q.C.B - P.C.B) * T}});
			}
		}
		for (size_t I = 2; I < In.size(); ++I) Fill(In[0], In[I - 1], In[I]);
	}

	void Fill(const Corner& A, const Corner& B, const Corner& C)
	{
		const Corner* V[3] = {&A, &B, &C};
		double X[3], Y[3], W[3];
		for (int I = 0; I < 3; ++I)
		{
			W[I] = 1 / V[I]->P.Z;
			X[I] = Out.W / 2.0 + V[I]->P.X * Scale * W[I];
			Y[I] = Out.H / 2.0 - V[I]->P.Y * Scale * W[I];
		}
		const double Area = (X[1] - X[0]) * (Y[2] - Y[0]) - (X[2] - X[0]) * (Y[1] - Y[0]);
		if (std::abs(Area) < 1e-9) return;
		const int X0 = std::max(0, static_cast<int>(std::min({X[0], X[1], X[2]}))), X1 = std::min(Out.W - 1, static_cast<int>(std::max({X[0], X[1], X[2]})) + 1);
		const int Y0 = std::max(0, static_cast<int>(std::min({Y[0], Y[1], Y[2]}))), Y1 = std::min(Out.H - 1, static_cast<int>(std::max({Y[0], Y[1], Y[2]})) + 1);
		for (int J = Y0; J <= Y1; ++J)
			for (int I = X0; I <= X1; ++I)
			{
				const double PX = I + 0.5, PY = J + 0.5;
				const double S1 = ((PX - X[0]) * (Y[2] - Y[0]) - (X[2] - X[0]) * (PY - Y[0])) / Area;
				const double S2 = ((X[1] - X[0]) * (PY - Y[0]) - (PX - X[0]) * (Y[1] - Y[0])) / Area;
				const double S0 = 1 - S1 - S2;
				if (S0 < 0 || S1 < 0 || S2 < 0) continue;
				const double Z = 1 / (S0 * W[0] + S1 * W[1] + S2 * W[2]);
				float& D = Out.Depth[static_cast<size_t>(J * Out.W + I)];
				if (Z >= D) continue;
				D = static_cast<float>(Z);
				const double K0 = S0 * W[0] * Z, K1 = S1 * W[1] * Z, K2 = S2 * W[2] * Z;
				const double H = 1 - std::exp(-Z / 5200);
				const auto Mix = [&](float P, float Q, float O, float M) { return static_cast<float>((P * K0 + Q * K1 + O * K2) * (1 - H) + M * H); };
				Out.Dot(I, J, {Mix(A.C.R, B.C.R, C.C.R, Haze.R), Mix(A.C.G, B.C.G, C.C.G, Haze.G), Mix(A.C.B, B.C.B, C.C.B, Haze.B)});
			}
	}

	void Draw(const CourseMesh::Mesh& M)
	{
		std::vector<Corner> V;
		for (size_t K = 0; K < M.Points.size(); ++K) V.push_back({M.Points[K], Lit(M.Colors[K], M.Normals[K])});
		for (size_t K = 0; K + 2 < M.Triangles.size(); K += 3)
			Triangle(V[static_cast<size_t>(M.Triangles[K])], V[static_cast<size_t>(M.Triangles[K + 1])], V[static_cast<size_t>(M.Triangles[K + 2])]);
	}

	void Cone(const Vec& Foot, double Radius, double Tall, const Color& C)
	{
		for (int I = 0; I < 10; ++I)
		{
			const double A = I * Pi / 5, B = (I + 1) * Pi / 5;
			const Vec N = Vec{std::cos(A), std::sin(A), 0.4}.Unit();
			const Color K = Lit(C, N);
			Triangle({Foot + Vec{std::cos(A), std::sin(A), 0} * Radius, K}, {Foot + Vec{std::cos(B), std::sin(B), 0} * Radius, K}, {Foot + Vec{0, 0, Tall}, K});
		}
	}

	void Bar(const Vec& A, const Vec& B, double Half, const Color& C)
	{
		const Vec D = (B - A).Unit();
		const Vec S = std::abs(D.Z) > 0.9 ? Vec{0, 1, 0} : Vec{-D.Y, D.X, 0}.Unit();
		const Vec T = std::abs(D.Z) > 0.9 ? Vec{1, 0, 0} : Vec{0, 0, 1};
		for (const Vec& E : {S * Half, T * Half})
		{
			Triangle({A - E, C}, {A + E, C}, {B + E, C});
			Triangle({A - E, C}, {B + E, C}, {B - E, C});
		}
	}
};

CourseMesh::Mesh Band(int Index)
{
	CourseMesh::Mesh M = CourseMesh::BandPoints(Index);
	const int First = CourseMesh::FirstColumn(Index), Row = CourseMesh::Across + 1;
	for (int I = 0; I < CourseMesh::BandCells; ++I)
		for (int J = 0; J < CourseMesh::Across; ++J)
		{
			if (CourseMesh::IsDropCell(Index * CourseMesh::BandCells + I, First + J)) continue;
			const int A = I * Row + J;
			M.Triangles.insert(M.Triangles.end(), {A, A + 1, A + Row, A + 1, A + Row + 1, A + Row});
		}
	return M;
}

void DrawProps(Camera& Cam, double From, double To)
{
	const Slope::Course& C = Slope::Active();
	const double Side = std::max(C.Edge, 33.0);
	for (double X = 0; X < C.Finish; X += 60)
		for (const double S : {-Side, Side})
		{
			const double Y = Slope::Center(X) + S, Z = Slope::Height(X, Y);
			if (X > From) Cam.Bar({X, Y, Z}, {X, Y, Z + 3}, 0.12, {0.02f, 0.12f, 0.6f});
		}
	for (const Slope::Ramp& R : C.Ramps)
	{
		const double X = R.Lip(), Y = Slope::RampY(R);
		for (const double S : {-R.HalfWidth, R.HalfWidth})
		{
			const double Z = Slope::Height(X - 1, Y + S);
			Cam.Bar({X - 1, Y + S, Z}, {X - 1, Y + S, Z + 3}, 0.12, {0.8f, 0.05f, 0.02f});
		}
		// The ice wall below the lip.
		for (double S = -R.HalfWidth - 7; S < R.HalfWidth + 7; S += 1)
		{
			const auto At = [&](double E, double Down) {
				const double Top = Slope::BaseHeight(X, Y + E) + R.Height * Slope::RampAcross(R, Y + E);
				return Vec{X - 3 * Down, Y + E, Top + (Slope::BaseHeight(X - 3, Y + E) - Top) * Down};
			};
			const Color Ice{0.10f, 0.30f, 0.50f};
			Cam.Triangle({At(S, 0), Ice}, {At(S + 1, 0), Ice}, {At(S, 1), Ice});
			Cam.Triangle({At(S + 1, 0), Ice}, {At(S + 1, 1), Ice}, {At(S, 1), Ice});
		}
	}
	for (const Slope::Rail& R : C.Rails)
	{
		const Slope::RailLine L = Slope::GetRail(R);
		Cam.Bar(L.A, L.B, 0.15, {0.9f, 0.40f, 0.02f});
		for (double T = 0; T <= 1; T += 0.125)
		{
			const Vec P = L.A + (L.B - L.A) * T;
			Cam.Bar({P.X, P.Y, Slope::Height(P.X, P.Y)}, P, 0.08, {0.08f, 0.08f, 0.1f});
		}
	}
	for (const CourseMesh::FarTree& T : CourseMesh::FarTrees())
	{
		Cam.Cone(T.Foot, 2.4 * T.Size, 10 * T.Size, {0.04f, 0.11f, 0.07f});
	}
	for (int I = static_cast<int>(From / Slope::PropCell); I < To / Slope::PropCell; ++I)
		for (int J = -9; J <= 9; ++J)
		{
			const Slope::Prop P = Slope::GetProp(I, J);
			if (!P.bExists || std::abs(P.Y - Slope::Center(P.X)) > Slope::HalfWidth + 6) continue;
			const Vec Foot{P.X, P.Y, Slope::Height(P.X, P.Y)};
			if (C.Props == Slope::Scenery::Trees)
			{
				Cam.Cone(Foot + Vec{0, 0, 1.4 * P.Size}, 2.1 * P.Size, 6.4 * P.Size, {0.03f, 0.10f, 0.06f});
				Cam.Cone(Foot + Vec{0, 0, 5.0 * P.Size}, 1.5 * P.Size, 5.4 * P.Size, {0.10f, 0.17f, 0.14f});
			}
			else if (C.Props == Slope::Scenery::IceSpires) Cam.Cone(Foot, 1.1 * P.Size, 9 * P.Size, {0.16f, 0.45f, 0.70f});
			else Cam.Cone(Foot - Vec{0, 0, 0.4}, 1.9 * P.Size, 2.8 * P.Size, {0.15f, 0.13f, 0.13f});
		}
}

/** The course from above. X goes right, 1 m = 1 pixel before the picture is made smaller. */
void Top(const std::string& Path)
{
	const Slope::Course& C = Slope::Active();
	const int W = static_cast<int>(C.Length()) + 160, H = 560;
	Picture Out(W, H);
	const auto Row = [H](double Y) { return static_cast<int>(H / 2 + Y - 40); };
	for (int I = 0; I < W; ++I)
		for (int J = 0; J < H; ++J)
		{
			const double X = I - 60, Y = J - H / 2 + 40;
			const Vec N = Slope::Normal(X, Y);
			const Vec Flat = Vec{N.X - C.Grade * 0.8 * N.Z, N.Y, N.Z}.Unit(); // Less general slope, so that the form is clear.
			const double L = std::max(0.0, Flat.Dot(Vec{-0.45, -0.60, 0.66}));
			Color K = CourseMesh::SnowColor(X, Y, N);
			const float Stone = K.A;
			K = {K.R * (1 - Stone) + 0.17f * Stone, K.G * (1 - Stone) + 0.155f * Stone, K.B * (1 - Stone) + 0.155f * Stone, 0.f};
			K = {static_cast<float>(K.R * (0.12 + 1.05 * L)), static_cast<float>(K.G * (0.16 + 1.0 * L)), static_cast<float>(K.B * (0.25 + 0.92 * L))};
			if (std::abs(std::abs(Y - Slope::Center(X)) - Slope::HalfWidth) < 0.7) K = {0.02f, 0.1f, 0.7f};
			for (const Slope::Ramp& R : C.Ramps)
			{
				const double U = X - R.X, V = std::abs(Y - Slope::RampY(R)) - R.HalfWidth;
				if (U > R.Length - 3 && U < R.Length + 2 && V < 2) K = {0.9f, 0.05f, 0.02f};
				else if (U > 0 && U < R.Length && std::abs(V) < 0.8) K = {0.9f, 0.05f, 0.02f};
			}
			if (std::abs(X - C.Finish) < 2 && std::abs(Y - Slope::Center(X)) < 32) K = {0.0f, 0.6f, 0.05f};
			Out.Dot(I, J, K);
		}
	const auto Block = [&](double X, double Y, int S, const Color& K) {
		for (int I = -S; I <= S; ++I) for (int J = -S; J <= S; ++J) Out.Dot(static_cast<int>(X) + 60 + I, Row(Y) + J, K);
	};
	// The routes, as lines of dots. The colours are in the order of the list in Scripts/terrain/courses.py.
	const Color Lines[] = {{0.02f, 0.25f, 0.9f}, {0.0f, 0.5f, 0.12f}, {0.6f, 0.02f, 0.55f}, {0.75f, 0.45f, 0.0f}};
	for (size_t K = 0; K < C.Routes.size(); ++K)
	{
		const std::vector<Slope::Point>& P = C.Routes[K].Points;
		for (size_t I = 1; I < P.size(); ++I)
			for (double X = P[I - 1].X; X < P[I].X; X += 9)
				Block(X, Slope::Center(X) + P[I - 1].Y + (P[I].Y - P[I - 1].Y) * (X - P[I - 1].X) / (P[I].X - P[I - 1].X), 1, Lines[K % 4]);
	}
	for (const Slope::Rail& R : C.Rails)
	{
		const Slope::RailLine L = Slope::GetRail(R);
		for (double T = 0; T <= 1; T += 0.01) Block(L.A.X + (L.B.X - L.A.X) * T, L.A.Y + (L.B.Y - L.A.Y) * T, 1, {1.0f, 0.35f, 0.0f});
	}
	for (int I = 0; I < C.Length() / Slope::PropCell; ++I)
		for (int J = -9; J <= 9; ++J)
		{
			const Slope::Prop P = Slope::GetProp(I, J);
			if (P.bExists) Block(P.X, P.Y, 1, C.Props == Slope::Scenery::Trees ? Color{0.0f, 0.10f, 0.03f} : C.Props == Slope::Scenery::IceSpires ? Color{0.0f, 0.2f, 0.5f} : Color{0.05f, 0.04f, 0.04f});
		}
	Out.Save(Path);
}
}

int main(int Count, char** Args)
{
	const std::string Folder = Count > 1 ? Args[1] : ".";
	const int Only = Count > 2 ? std::atoi(Args[2]) : -1;
	for (int Index = 0; Index < static_cast<int>(Slope::All().size()); ++Index)
	{
		if (Only >= 0 && Only != Index) continue;
		Slope::Select(Index);
		const Slope::Course& C = Slope::Active();
		std::string Name = C.Name;
		std::replace(Name.begin(), Name.end(), ' ', '-');
		Top(Folder + "/" + Name + "-top.ppm");
		std::vector<CourseMesh::Mesh> Bands;
		for (int B = 0; B < CourseMesh::BandCount(); ++B) Bands.push_back(Band(B));
		const CourseMesh::Mesh Far = CourseMesh::MakeFar();
		// X, distance from the centre line, height above the snow. A negative height looks uphill.
		std::vector<Vec> Places;
		for (int A = 3; A + 2 < Count; A += 3) Places.push_back({std::atof(Args[A]), std::atof(Args[A + 1]), std::atof(Args[A + 2])});
		if (Places.empty()) Places = {{60, 0, 1.7}, {C.Finish * 0.40, 0, 1.7}, {C.Finish * 0.68, 0, 1.7}, {C.Finish - 130, 0, 1.7}};
		int Number = 0;
		for (const Vec& P : Places)
		{
			Picture Out(2560, 1440);
			const double Y = Slope::Center(P.X) + P.Y, AheadX = P.X + (P.Z < 0 ? -110 : 110), AheadY = Slope::Center(AheadX) + P.Y * 0.7;
			const Vec Eye{P.X, Y, Slope::Height(P.X, Y) + std::abs(P.Z)}, Look{AheadX, AheadY, Slope::BaseHeight(AheadX, AheadY) + 14};
			Camera Cam(Out, Eye, Look - Eye, 95);
			Cam.Draw(Far);
			for (const CourseMesh::Mesh& M : Bands) if (P.Z < 0 || M.Points.back().X > P.X - 5) Cam.Draw(M);
			DrawProps(Cam, P.X - 5, P.X + 1500);
			Out.Save(Folder + "/" + Name + "-view" + std::to_string(++Number) + ".ppm");
		}
	}
}
