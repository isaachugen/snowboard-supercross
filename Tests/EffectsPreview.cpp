// Draws the race display and the particles to pictures, without Unreal. Not a part of Tests/run.sh.
// Usage: g++ -std=c++20 -O2 Tests/EffectsPreview.cpp -o /tmp/preview && /tmp/preview OUT_FOLDER && python3 Tests/effects_preview_text.py OUT_FOLDER ROBOTO_FOLDER
// The materials of Scripts/make_effect_materials.py are written again in Cover(). Keep the two equal.
// Only the snow is different: here it is a round spot. Tools/preview shows it with its real picture snow_puff.jpg.

#include "../Source/SnowboardSupercross/HudLayout.h"
#include "../Source/SnowboardSupercross/SnowFx.h"

#include <cstdio>
#include <memory>
#include <string>

using namespace RiderSim;

struct Image
{
	int W, H;
	std::vector<float> Rgb, Depth;
	Image(int InW, int InH) : W(InW), H(InH), Rgb(static_cast<size_t>(InW * InH * 3)), Depth(static_cast<size_t>(InW * InH), 1e9f) {}
};
struct Corner { double X, Y, Depth, U, V; std::array<float, 4> C; };

static float Curve(double Linear) { const double T = Linear * (2.51 * Linear * 0.36 + 0.03) / (Linear * (2.43 * Linear * 0.36 + 0.59) * 0.6 + 0.14); return static_cast<float>(std::pow(std::clamp(T, 0.0, 1.0), 1 / 2.2)); }

template <typename Shade>
static void Fill(Image& I, const Corner& A, const Corner& B, const Corner& C, bool bWrite, Shade Color)
{
	const double Area = (B.X - A.X) * (C.Y - A.Y) - (B.Y - A.Y) * (C.X - A.X);
	if (std::abs(Area) < 1e-9) return;
	const int X0 = std::max(0, static_cast<int>(std::min({A.X, B.X, C.X}))), X1 = std::min(I.W - 1, static_cast<int>(std::max({A.X, B.X, C.X})));
	const int Y0 = std::max(0, static_cast<int>(std::min({A.Y, B.Y, C.Y}))), Y1 = std::min(I.H - 1, static_cast<int>(std::max({A.Y, B.Y, C.Y})));
	for (int Y = Y0; Y <= Y1; ++Y) for (int X = X0; X <= X1; ++X)
	{
		const double PX = X + 0.50013, PY = Y + 0.50037; // Never exactly on an edge between two triangles.
		const double WB = ((PX - A.X) * (C.Y - A.Y) - (PY - A.Y) * (C.X - A.X)) / Area;
		const double WC = ((B.X - A.X) * (PY - A.Y) - (B.Y - A.Y) * (PX - A.X)) / Area;
		const double WA = 1 - WB - WC;
		if (WA < 0 || WB < 0 || WC < 0) continue;
		const double IA = WA / A.Depth, IB = WB / B.Depth, IC = WC / C.Depth, Sum = IA + IB + IC;
		const double Depth = 1 / Sum;
		const size_t K = static_cast<size_t>(Y * I.W + X);
		if (Depth > I.Depth[K]) continue;
		const auto Lerp = [&](double VA, double VB, double VC) { return (VA * IA + VB * IB + VC * IC) / Sum; };
		std::array<float, 4> Mixed;
		for (size_t J = 0; J < 4; ++J) Mixed[J] = static_cast<float>(Lerp(A.C[J], B.C[J], C.C[J]));
		const std::array<float, 4> O = Color(Lerp(A.U, B.U, C.U), Lerp(A.V, B.V, C.V), Mixed, I.Depth[K] - Depth);
		for (size_t J = 0; J < 3; ++J) I.Rgb[K * 3 + J] += (O[J] - I.Rgb[K * 3 + J]) * O[3];
		if (bWrite) I.Depth[K] = static_cast<float>(Depth);
	}
}

struct Lens
{
	SnowFx::View V;
	double Focus;
	bool Project(const Vec& P, Corner& Out, const Image& I) const
	{
		const Vec D = P - V.Pos;
		Out.Depth = D.Dot(V.Forward);
		if (Out.Depth < 0.15) return false;
		Out.X = I.W / 2.0 + Focus * D.Dot(V.Right) / Out.Depth;
		Out.Y = I.H / 2.0 - Focus * D.Dot(V.Up) / Out.Depth;
		return true;
	}
};

/** The materials in linear light: soft sprite, light point, streak. */
static std::array<float, 4> Cover(int Layer, double U, double V, const std::array<float, 4>& C, double Behind)
{
	double A;
	float Gain = 1;
	if (Layer == SnowFx::Hot || Layer == SnowFx::Wind)
	{
		const double Across = std::clamp(4 * V * (1 - V), 0.0, 1.0);
		A = Across * Across * std::clamp(4 * U * (1 - U), 0.0, 1.0);
		if (Layer == SnowFx::Hot) Gain = 2.0f;
	}
	else
	{
		const double Round = std::clamp(1 - 4 * ((U - 0.5) * (U - 0.5) + (V - 0.5) * (V - 0.5)), 0.0, 1.0);
		A = Round * Round;
		if (Layer == SnowFx::Glow) Gain = 2.0f;
		else if (Layer == SnowFx::Shadow || Layer == SnowFx::Target) Behind = 1;
		else { A *= 0.72 + 0.28 * std::sin(2 * Pi * 1.7 * U) * std::sin(2 * Pi * 1.7 * V); Gain = 0.85f; }
	}
	A *= C[3] * std::clamp(Behind / 0.3, 0.0, 1.0);
	return {C[0] * Gain, C[1] * Gain, C[2] * Gain, static_cast<float>(std::clamp(A, 0.0, 1.0))};
}

static void Scene(Image& I, const Lens& L, const SnowFx::System& Fx, const Rider& R)
{
	const Vec Sun = Vec{0.5, 0.6, 0.45}.Unit();
	for (int Y = 0; Y < I.H; ++Y) for (int X = 0; X < I.W; ++X)
	{
		const Vec D = (L.V.Forward + L.V.Right * ((X - I.W / 2.0) / L.Focus) + L.V.Up * ((I.H / 2.0 - Y) / L.Focus)).Unit();
		const double T = std::clamp(D.Z * 1.6 + 0.5, 0.0, 1.0);
		const size_t K = static_cast<size_t>((Y * I.W + X) * 3);
		I.Rgb[K] = static_cast<float>(0.55 - 0.42 * T); I.Rgb[K + 1] = static_cast<float>(0.66 - 0.40 * T); I.Rgb[K + 2] = static_cast<float>(0.80 - 0.25 * T);
	}
	const auto Face = [&](const std::array<Vec, 4>& P, const std::array<float, 3>& C)
	{
		std::array<Corner, 4> Q;
		for (size_t J = 0; J < 4; ++J) { if (!L.Project(P[J], Q[J], I)) return; Q[J].C = {C[0], C[1], C[2], 1}; Q[J].U = Q[J].V = 0; }
		const auto Plain = [](double, double, const std::array<float, 4>& M, double) { return M; };
		Fill(I, Q[0], Q[1], Q[2], true, Plain);
		Fill(I, Q[0], Q[2], Q[3], true, Plain);
	};
	const auto Lit = [&](const Vec& N, double Haze) { const double B = 0.30 + 0.62 * std::max(0.0, N.Dot(Sun)); return std::array<float, 3>{static_cast<float>(B * 0.95 + Haze * (0.5 - B)), static_cast<float>(B + Haze * (0.6 - B)), static_cast<float>(B * 1.06 + Haze * (0.74 - B))}; };
	for (double X = std::floor(R.Pos.X) - 14; X < R.Pos.X + 420;)
	{
		const double Step = X < R.Pos.X + 40 ? 0.5 : 4;
		const double C = std::floor(Slope::Center(X));
		for (double Y = C - 72; Y < C + 72; Y += Step * 2)
		{
			const double E = Y + Step * 2, D = X + Step;
			if (Slope::IsDrop(X + Step / 2, Y)) continue;
			Face({Vec{X, Y, Slope::Height(X, Y)}, {D, Y, Slope::Height(D, Y)}, {D, E, Slope::Height(D, E)}, {X, E, Slope::Height(X, E)}},
				Lit(Slope::Normal(X, Y), std::clamp((X - R.Pos.X) / 500, 0.0, 0.8)));
		}
		X += Step;
	}
	for (const Slope::Rail& Bar : Slope::Active().Rails)
	{
		const Slope::RailLine Line = Slope::GetRail(Bar);
		if (Line.B.X > R.Pos.X - 5 && Line.A.X < R.Pos.X + 100) for (int J = 0; J < 60; ++J)
		{
			const Vec A = Line.A + (Line.B - Line.A) * (J / 60.0), B = Line.A + (Line.B - Line.A) * ((J + 1) / 60.0);
			Face({A + Vec{0, -0.1, 0}, B + Vec{0, -0.1, 0}, B + Vec{0, 0.1, 0}, A + Vec{0, 0.1, 0}}, {0.7f, 0.2f, 0.05f});
		}
	}
	const Vec F = R.bAir ? R.Vel.Unit() : R.Forward(), Side = Vec{-F.Y, F.X, 0}.Unit(), P = R.Pos;
	Face({P - F * 0.8 - Side * 0.15, P + F * 0.8 - Side * 0.15, P + F * 0.8 + Side * 0.15, P - F * 0.8 + Side * 0.15}, {0.02f, 0.02f, 0.03f});
	const Vec Wide = L.V.Right * 0.22, Top = R.CrashLeft > 0 ? Side * 1.6 : Vec{0, 0, 1.7};
	Face({P - Wide, P + Wide, P + Wide + Top, P - Wide + Top}, {0.05f, 0.12f, 0.35f});

	for (int Layer = 0; Layer < SnowFx::LayerCount; ++Layer)
	{
		const auto& All = Fx.Get(static_cast<SnowFx::Layer>(Layer));
		for (size_t Q = 0; Q + 3 < All.size(); Q += 4)
		{
			std::array<Corner, 4> C;
			bool bOk = true;
			for (size_t J = 0; J < 4 && bOk; ++J)
			{
				const SnowFx::Vertex& V = All[Q + J];
				bOk = L.Project({V.X, V.Y, V.Z}, C[J], I);
				float U0, V0;
				SnowFx::System::Corner(Layer, static_cast<int>(Q / 4), static_cast<int>(J), U0, V0);
				C[J].U = U0;
				C[J].V = V0;
				C[J].C = {V.R, V.G, V.B, V.A};
			}
			if (!bOk) continue;
			const auto Paint = [Layer](double U, double V, const std::array<float, 4>& M, double Behind) { return Cover(Layer, U, V, M, Behind); };
			Fill(I, C[0], C[1], C[2], false, Paint);
			Fill(I, C[0], C[2], C[3], false, Paint);
		}
	}
	for (float& V : I.Rgb) V = Curve(V);
}

static void Save(Image& I, const HudLayout::DrawList* Hud, const std::string& Path)
{
	std::fill(I.Depth.begin(), I.Depth.end(), 1e9f);
	if (Hud)
	{
		for (size_t K = 0; K + 2 < Hud->Triangles.size(); K += 3)
		{
			std::array<Corner, 3> C;
			for (size_t J = 0; J < 3; ++J) { const HudLayout::Vertex& V = Hud->Triangles[K + J]; C[J] = {V.X, V.Y, 1, 0, 0, {V.C.R, V.C.G, V.C.B, V.C.A}}; }
			Fill(I, C[0], C[1], C[2], false, [](double, double, const std::array<float, 4>& M, double) { return M; });
		}
		if (FILE* T = std::fopen((Path + ".txt").c_str(), "w"))
		{
			for (const HudLayout::Text& X : Hud->Texts)
			{
				std::fprintf(T, "%f %f %f %f %d %d %f %f %f %f %f %f %f %s\n", X.X, X.Y, X.Size, X.Scale, static_cast<int>(X.Side), static_cast<int>(X.Style), X.C.R, X.C.G, X.C.B, X.C.A, X.Angle, X.Edge, X.EdgeColor.A, X.Words.c_str());
			}
			std::fclose(T);
		}
	}
	if (FILE* Out = std::fopen((Path + ".ppm").c_str(), "wb"))
	{
		std::fprintf(Out, "P6\n%d %d\n255\n", I.W, I.H);
		for (float V : I.Rgb) std::fputc(static_cast<int>(std::clamp(V, 0.f, 1.f) * 255 + 0.5f), Out);
		std::fclose(Out);
	}
}

struct Run
{
	Rider R;
	SnowFx::System Fx;
	HudLayout::State Hud;
	Vec Look{1, 0, 0};
	double TuckView = 0;
	Lens L;

	void Aim()
	{
		// The same camera as SnowRiderPawn, without shake.
		const double Back = 7.5 - 3.2 * TuckView, High = 3.0 - 1.7 * TuckView;
		Vec Eye = R.Pos - Look * Back + Vec{0, 0, High};
		Eye.Z = std::max(Eye.Z, Slope::Height(Eye.X, Eye.Y) + 0.9);
		const Vec F = (R.Pos + Look * 5.0 + Vec{0, 0, 1} - Eye).Unit(), Right = Vec{-F.Y, F.X, 0}.Unit();
		L.V = {Eye, F, Right, SnowFx::Cross(F, Right)};
	}
	void Frame(const Controls& C)
	{
		R.Step(C, 1 / 60.0);
		Look = (Look + (R.Vel.Unit() - Look) * (4 / 60.0)).Unit();
		TuckView += ((R.bTucked && !R.bAir ? 1 : 0) - TuckView) * 0.1;
		Aim();
		Fx.Step(R, L.V, 1 / 60.0);
		Hud.Update(R, 1 / 60.0, false);
	}
	void Shot(const std::string& Path, int W, int H, bool bHud)
	{
		Image I(W, H);
		L.Focus = W / 2.0 / std::tan((85 + std::clamp((R.SpeedKmh() - 60) / 190, 0.0, 1.0) * 20 + 12 * TuckView) / 2 * Rad);
		Scene(I, L, Fx, R);
		HudLayout::DrawList List;
		HudLayout::Build(List, Hud, R, W, H, {R.Pos.X - 160});
		Save(I, bHud ? &List : nullptr, Path);
		std::printf("%-12s x %.0f  %.0f km/h  carve %.2f  live %d %d %d %d %d  triangles %zu\n", Path.substr(Path.rfind('/') + 1).c_str(), R.Pos.X, R.SpeedKmh(), Fx.Carve(),
			Fx.Live(SnowFx::Snow), Fx.Live(SnowFx::Hot), Fx.Live(SnowFx::Glow), Fx.Live(SnowFx::Flakes), Fx.Live(SnowFx::Wind), List.Triangles.size() / 3);
	}
};

int main(int Count, char** Args)
{
	const std::string Out = std::string(Count > 1 ? Args[1] : ".") + "/";
	Slope::Select(0);
	const auto Go = [](Run& G, double Seconds, Controls C) { for (int I = 0; I < Seconds * 60; ++I) G.Frame(C); };
	Controls Tuck; Tuck.bTuck = true;
	Controls Left; Left.Steer = -1;
	Controls Right; Right.Steer = 1;
	{
		auto G = std::make_unique<Run>();
		G->Aim();
		G->Fx.Step(G->R, G->L.V, 1 / 60.0);
		G->Hud.Update(G->R, 0.75, false);
		G->Shot(Out + "1_countdown", 1600, 900, true);
	}
	{
		auto G = std::make_unique<Run>();
		Go(*G, 4, Tuck); G->Shot(Out + "2_tuck", 1600, 900, true);
		Go(*G, 0.4, Left); Go(*G, 0.45, Right); G->Shot(Out + "3_carve", 1600, 900, true);
		Go(*G, 0.7, Left); G->Shot(Out + "4_carve_left", 1600, 900, false);
	}
	for (const bool bCrash : {false, true})
	{
		auto G = std::make_unique<Run>();
		G->R.Pos = {150, 0, Slope::Height(150, 0)}; G->R.Vel = {38, 0, -16}; G->R.Time = 5;
		Controls C; C.bCrouch = true;
		while (!G->R.bAir) { C.bCrouch = G->R.Pos.X < 293; G->Frame(C); }
		while (G->R.bAir)
		{
			Controls A; A.SpinYaw = G->R.AirTime < 0.9 || bCrash; A.bGrabRear = G->R.AirTime < 1.4; A.SpinFlip = G->R.AirTime < 0.8;
			if (bCrash) A.SpinFlip = 1;
			G->Frame(A);
			if (!bCrash && std::abs(G->R.AirTime - 0.95) < 0.008) G->Shot(Out + "5a_air", 1600, 900, true);
		}
		Go(*G, bCrash ? 0.2 : 0.16, {});
		G->Shot(Out + (bCrash ? "6_crash" : "5_landing"), 1600, 900, true);
	}
	{
		auto G = std::make_unique<Run>();
		G->R.Pos = {390, 12 + Slope::Center(400), Slope::Height(390, 12)}; G->R.Vel = {38, 0, -16}; G->R.Time = 9;
		Go(*G, 0.9, {}); G->Shot(Out + "7_rail", 1600, 900, true);
	}
	for (const bool bRush : {false, true})
	{
		auto G = std::make_unique<Run>();
		G->R.Pos = {320, 0, Slope::Height(320, 0)}; G->R.Vel = {45, 0, -19}; G->R.Time = 20; G->R.Boost = 0.8; G->R.Score = 12450;
		if (bRush) { G->R.bRush = true; G->R.RushLeft = 8; G->R.Boost = 1; G->R.Combo = 4; G->R.ComboPoints = 3650; G->R.ComboLeft = 3.4; }
		G->Hud.Update(G->R, 0, true);
		G->Hud.Trick = {"Backside 720 Indy", "+650", "REPEAT  HALF POINTS", HudLayout::Sky, -0.3, 1.9, 5};
		G->Hud.Landing = {"PERFECT LANDING", "", "AIR 2.4 s", HudLayout::Mint, -0.3, 1.9};
		Controls C; C.bBoost = true;
		Go(*G, 0.8, C); C.Steer = 0.6; C.SpinYaw = 1; Go(*G, 0.3, C);
		G->Shot(Out + (bRush ? "9_rush_split" : "8_boost"), 1600, bRush ? 450 : 900, true);
	}
	{
		auto G = std::make_unique<Run>();
		G->R.Pos = {2300, 0, Slope::Height(2300, 0)}; G->R.Vel = {45, 0, -19}; G->R.Time = 84; G->R.Score = 23650;
		Go(*G, 4, Tuck); G->Shot(Out + "10_finish", 1600, 900, true);
		G->Shot(Out + "11_finish_split", 800, 450, true);
	}
	for (const bool bLive : {true, false})
	{
		// A signature trick: live with the warning, then the large graffiti.
		auto G = std::make_unique<Run>();
		G->R.bRush = true; G->R.RushLeft = 9; G->R.Boost = 1; G->R.Time = 30;
		G->R.Pos = {150, 0, Slope::Height(150, 0)}; G->R.Vel = {48, 0, -20};
		Controls C; C.bCrouch = true; C.bBoost = true;
		while (!G->R.bAir) { C.bCrouch = G->R.Pos.X < 293; G->Frame(C); }
		while (G->R.bAir)
		{
			Controls A;
			A.SpinYaw = G->R.AirTime < 0.9; A.SpinFlip = -1.0 * (G->R.AirTime < 0.5);
			A.Lean = 1; A.bGrabBoth = G->Hud.GroundIn > 0.5;
			G->Frame(A);
			if (bLive && G->Hud.GroundIn < 0.7) break;
		}
		if (!bLive) Go(*G, 0.7, {});
		G->Shot(Out + (bLive ? "12_signature_live" : "13_signature"), 1600, 900, true);
	}
	return 0;
}
