// Helper of Art/make_rider.py and Art/render_rider.py. It uses the same code as the game, so the model and the pictures
// cannot differ from it. Compile: c++ -std=c++20 -O2 Art/rider_tool.cpp -o rider_tool
//   rider_tool bones                     Bind pose of all bones, as text
//   rider_tool drape IN OUT              Lets the cloth of the model hang on the body
//   rider_tool bake IN OUT               Draws triangles into a texture
//   rider_tool shots MESH OUT SCENE...   Moves the mesh with the pose, the wind and the ripples
#include "../Source/SnowboardSupercross/ClothWind.h"
#include "../Source/SnowboardSupercross/RiderSim.h"

#include <cstdint>
#include <cstring>
#include <fstream>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

using namespace ClothWind;
using RiderPose::State;

struct F3 { float X = 0, Y = 0, Z = 0; };
static F3 operator+(F3 A, F3 B) { return {A.X + B.X, A.Y + B.Y, A.Z + B.Z}; }
static F3 operator-(F3 A, F3 B) { return {A.X - B.X, A.Y - B.Y, A.Z - B.Z}; }
static F3 operator*(F3 A, float S) { return {A.X * S, A.Y * S, A.Z * S}; }
static float Dot(F3 A, F3 B) { return A.X * B.X + A.Y * B.Y + A.Z * B.Z; }
static float Size(F3 A) { return std::sqrt(Dot(A, A)); }
static F3 Norm(F3 A) { const float S = Size(A); return S > 1e-12f ? A * (1 / S) : F3{0, 0, 1}; }

template <class T> static std::vector<T> Get(std::ifstream& In, size_t Count)
{
	std::vector<T> Out(Count);
	In.read(reinterpret_cast<char*>(Out.data()), static_cast<std::streamsize>(Count * sizeof(T)));
	return Out;
}
template <class T> static T One(std::ifstream& In) { return Get<T>(In, 1)[0]; }
template <class T> static void Put(std::ofstream& Out, const std::vector<T>& V) { Out.write(reinterpret_cast<const char*>(V.data()), static_cast<std::streamsize>(V.size() * sizeof(T))); }

static int Bones()
{
	const Body& B = BindBody();
	const auto Row = [](const char* Name, const Vec& P, const Vec& End) { std::printf("%s %.6f %.6f %.6f %.6f %.6f %.6f\n", Name, P.X, P.Y, P.Z, End.X, End.Y, End.Z); };
	for (int I = 0; I < RiderPose::PartCount; ++I)
	{
		const RiderPose::Placed& Q = B[I];
		std::printf("part %d %.8f %.8f %.8f %.8f %.8f %.8f %.8f\n", I, Q.Pos.X, Q.Pos.Y, Q.Pos.Z, Q.Rot.X, Q.Rot.Y, Q.Rot.Z, Q.Rot.W);
	}
	using namespace RiderPose;
	// The part that gives the place of each bone. The chains follow.
	static const int At[HoodFirst] = {0, Pelvis, Torso, Head, UpperArmL, UpperArmR, LowerArmL, LowerArmR, HandL, HandR, UpperLegL, UpperLegR, LowerLegL, LowerLegR, BootL, BootR,
		Torso, Head, UpperArmL, UpperArmR, UpperArmL, UpperArmR, LowerArmL, LowerArmR, UpperLegL, UpperLegR, UpperLegL, UpperLegR, LowerLegL, LowerLegR, BootL, BootR,
		UpperArmL, UpperArmR, LowerArmL, LowerArmR, UpperLegL, UpperLegR, LowerLegL, LowerLegR, Torso};
	char Name[32];
	for (int I = 0; I < HoodFirst; ++I)
	{
		BoneName(I, Name);
		const Vec P = I == 0 ? Vec() : B[At[I]].Pos;
		Row(Name, P, P + Vec{0, 0, 0.06});
	}
	for (int C = 0; C < ChainCount; ++C)
	{
		const Chain K = ChainAt(C);
		for (int N = 0; N < K.Count; ++N) { BoneName(K.First + N, Name); Row(Name, BindNode(C, N), BindNode(C, N + 1)); }
	}
	return 0;
}

// ---------------------------------------------------------------- Cloth for the model

/** A grid of distances to the body. */
struct Field
{
	F3 Low; float Cell = 0.01f; int Nx = 0, Ny = 0, Nz = 0; std::vector<float> D;
	float At(F3 P, F3* Slope = nullptr) const
	{
		const float X = std::clamp((P.X - Low.X) / Cell, 0.0f, Nx - 1.01f), Y = std::clamp((P.Y - Low.Y) / Cell, 0.0f, Ny - 1.01f), Z = std::clamp((P.Z - Low.Z) / Cell, 0.0f, Nz - 1.01f);
		const int I = static_cast<int>(X), J = static_cast<int>(Y), K = static_cast<int>(Z);
		const float U = X - I, V = Y - J, W = Z - K;
		float C[8];
		for (int N = 0; N < 8; ++N) C[N] = D[static_cast<size_t>(((I + (N & 1)) * Ny + J + ((N >> 1) & 1)) * Nz + K + (N >> 2))];
		const auto L = [](float A, float B, float T) { return A + (B - A) * T; };
		const float X00 = L(C[0], C[1], U), X10 = L(C[2], C[3], U), X01 = L(C[4], C[5], U), X11 = L(C[6], C[7], U);
		if (Slope)
		{
			*Slope = Norm({L(L(C[1] - C[0], C[3] - C[2], V), L(C[5] - C[4], C[7] - C[6], V), W), L(L(C[2] - C[0], C[3] - C[1], U), L(C[6] - C[4], C[7] - C[5], U), W),
				L(L(C[4] - C[0], C[5] - C[1], U), L(C[6] - C[2], C[7] - C[3], U), V)});
		}
		return L(L(X00, X10, V), L(X01, X11, V), W);
	}
};

/**
 * XPBD with small steps. File: points, links, steps; field; places; weights (0 = fixed); room to the body for each point;
 * links (a, b); rest lengths; softness.
 */
static int Drape(const char* From, const char* To)
{
	std::ifstream In(From, std::ios::binary);
	const std::vector<int32_t> N = Get<int32_t>(In, 3);
	const size_t Points = static_cast<size_t>(N[0]), Links = static_cast<size_t>(N[1]);
	const float Gravity = One<float>(In), Thick = One<float>(In), Slip = One<float>(In);
	Field Skin;
	const std::vector<int32_t> G = Get<int32_t>(In, 3);
	Skin.Nx = G[0]; Skin.Ny = G[1]; Skin.Nz = G[2];
	Skin.Low = One<F3>(In); Skin.Cell = One<float>(In);
	Skin.D = Get<float>(In, static_cast<size_t>(G[0]) * static_cast<size_t>(G[1]) * static_cast<size_t>(G[2]));
	std::vector<F3> P = Get<F3>(In, Points);
	const std::vector<float> Mass = Get<float>(In, Points), Room = Get<float>(In, Points);
	const std::vector<int32_t> L = Get<int32_t>(In, Links * 2);
	const std::vector<float> Rest = Get<float>(In, Links), Soft = Get<float>(In, Links);
	if (!In) { std::fprintf(stderr, "The cloth file is too short.\n"); return 1; }

	std::vector<F3> V(Points), Old(Points);
	const float Dt = 1.0f / 600;
	const float Cell = Thick;
	std::vector<int32_t> Head, Next(Points);
	const size_t Table = 1u << 18;
	const auto Hash = [&](int X, int Y, int Z) { return (static_cast<uint32_t>(X) * 73856093u ^ static_cast<uint32_t>(Y) * 19349663u ^ static_cast<uint32_t>(Z) * 83492791u) & (Table - 1); };
	std::vector<std::pair<int32_t, int32_t>> Close;
	const std::vector<F3> Start = P;
	for (int Step = 0; Step < N[2]; ++Step)
	{
		if (Thick > 0 && Step % 10 == 0)
		{
			// Points that come near each other, but are not neighbours in the cloth.
			Head.assign(Table, -1);
			Close.clear();
			for (size_t I = 0; I < Points; ++I)
			{
				const int X = static_cast<int>(std::floor(P[I].X / Cell)), Y = static_cast<int>(std::floor(P[I].Y / Cell)), Z = static_cast<int>(std::floor(P[I].Z / Cell));
				for (int D = 0; D < 27; ++D)
				{
					for (int32_t J = Head[Hash(X + D % 3 - 1, Y + D / 3 % 3 - 1, Z + D / 9 - 1)]; J >= 0; J = Next[static_cast<size_t>(J)])
					{
						const size_t Q = static_cast<size_t>(J);
						if (Dot(P[I] - P[Q], P[I] - P[Q]) < 1.6f * Thick * Thick && Dot(Start[I] - Start[Q], Start[I] - Start[Q]) > 2.2f * Thick * Thick) Close.push_back({static_cast<int32_t>(I), J});
					}
				}
				const uint32_t H = Hash(X, Y, Z);
				Next[I] = Head[H];
				Head[H] = static_cast<int32_t>(I);
			}
		}
		for (size_t I = 0; I < Points; ++I)
		{
			Old[I] = P[I];
			if (Mass[I] <= 0) continue;
			V[I] = V[I] * 0.994f;
			V[I].Z -= Gravity * Dt;
			const float Rate = Size(V[I]);
			if (Rate > 2) V[I] = V[I] * (2 / Rate);
			P[I] = P[I] + V[I] * Dt;
		}
		for (size_t K = 0; K < Links; ++K)
		{
			const size_t A = static_cast<size_t>(L[2 * K]), B = static_cast<size_t>(L[2 * K + 1]);
			const float W = Mass[A] + Mass[B];
			if (W <= 0) continue;
			const F3 Line = P[B] - P[A];
			const float Far = Size(Line);
			if (Far < 1e-9f) continue;
			const F3 Fix = Line * ((Far - Rest[K]) / (Far * (W + Soft[K] / (Dt * Dt))));
			P[A] = P[A] + Fix * Mass[A];
			P[B] = P[B] - Fix * Mass[B];
		}
		for (const auto& [A, B] : Close)
		{
			const F3 Line = P[static_cast<size_t>(B)] - P[static_cast<size_t>(A)];
			const float Far = Size(Line), W = Mass[static_cast<size_t>(A)] + Mass[static_cast<size_t>(B)];
			if (Far >= Thick || Far < 1e-9f || W <= 0) continue;
			const F3 Fix = Line * (0.5f * (Far - Thick) / (Far * W));
			P[static_cast<size_t>(A)] = P[static_cast<size_t>(A)] + Fix * Mass[static_cast<size_t>(A)];
			P[static_cast<size_t>(B)] = P[static_cast<size_t>(B)] - Fix * Mass[static_cast<size_t>(B)];
		}
		for (size_t I = 0; I < Points; ++I)
		{
			if (Mass[I] <= 0) continue;
			F3 Out;
			const float D = Skin.At(P[I], &Out) - Room[I];
			if (D < 0)
			{
				const F3 Way = P[I] - Old[I];
				const F3 Slide = Way - Out * Dot(Way, Out);
				P[I] = P[I] - Out * D - Slide * Slip; // Slip: 0 = ice, 1 = glue.
			}
			V[I] = (P[I] - Old[I]) * (1 / Dt);
		}
	}
	std::ofstream Out(To, std::ios::binary);
	Put(Out, P);
	return 0;
}

/** File: size, channels, corner count; for each corner u, v and the values. Later triangles win. Empty places get the nearest value. */
static int Bake(const char* From, const char* To)
{
	std::ifstream In(From, std::ios::binary);
	const std::vector<int32_t> N = Get<int32_t>(In, 3);
	const int Wide = N[0], Channels = N[1], Stride = Channels + 2;
	const std::vector<float> C = Get<float>(In, static_cast<size_t>(N[2]) * static_cast<size_t>(Stride));
	if (!In) return 1;
	std::vector<float> Image(static_cast<size_t>(Wide) * static_cast<size_t>(Wide) * static_cast<size_t>(Channels));
	std::vector<uint8_t> Full(static_cast<size_t>(Wide) * static_cast<size_t>(Wide));
	for (size_t T = 0; T + 2 < static_cast<size_t>(N[2]); T += 3)
	{
		const float* A = &C[T * static_cast<size_t>(Stride)];
		const float* B = A + Stride;
		const float* D = B + Stride;
		const float Ax = A[0] * Wide - 0.5f, Ay = A[1] * Wide - 0.5f, Bx = B[0] * Wide - 0.5f, By = B[1] * Wide - 0.5f, Dx = D[0] * Wide - 0.5f, Dy = D[1] * Wide - 0.5f;
		const float Area = (Bx - Ax) * (Dy - Ay) - (By - Ay) * (Dx - Ax);
		if (std::abs(Area) < 1e-9f) continue;
		const int X0 = std::max(0, static_cast<int>(std::floor(std::min({Ax, Bx, Dx})))), X1 = std::min(Wide - 1, static_cast<int>(std::ceil(std::max({Ax, Bx, Dx}))));
		const int Y0 = std::max(0, static_cast<int>(std::floor(std::min({Ay, By, Dy})))), Y1 = std::min(Wide - 1, static_cast<int>(std::ceil(std::max({Ay, By, Dy}))));
		for (int Y = Y0; Y <= Y1; ++Y)
		{
			for (int X = X0; X <= X1; ++X)
			{
				const float U = ((X - Ax) * (Dy - Ay) - (Y - Ay) * (Dx - Ax)) / Area, V = ((Bx - Ax) * (Y - Ay) - (By - Ay) * (X - Ax)) / Area;
				if (U < -0.001f || V < -0.001f || U + V > 1.001f) continue;
				const size_t At = static_cast<size_t>(Y) * static_cast<size_t>(Wide) + static_cast<size_t>(X);
				Full[At] = 1;
				for (int K = 0; K < Channels; ++K) Image[At * static_cast<size_t>(Channels) + static_cast<size_t>(K)] = A[2 + K] * (1 - U - V) + B[2 + K] * U + D[2 + K] * V;
			}
		}
	}
	// A border of some pixels, so that small copies of the texture do not mix in black.
	for (int Round = 1; Round <= 12; ++Round)
	{
		std::vector<uint8_t> Was = Full;
		for (int Y = 0; Y < Wide; ++Y)
		{
			for (int X = 0; X < Wide; ++X)
			{
				const size_t At = static_cast<size_t>(Y) * static_cast<size_t>(Wide) + static_cast<size_t>(X);
				if (Was[At]) continue;
				for (const auto& [Dx, Dy] : {std::pair<int, int>{1, 0}, {-1, 0}, {0, 1}, {0, -1}})
				{
					const int Px = X + Dx, Py = Y + Dy;
					if (Px < 0 || Py < 0 || Px >= Wide || Py >= Wide) continue;
					const size_t Q = static_cast<size_t>(Py) * static_cast<size_t>(Wide) + static_cast<size_t>(Px);
					if (!Was[Q]) continue;
					for (size_t K = 0; K < static_cast<size_t>(Channels); ++K) Image[At * static_cast<size_t>(Channels) + K] = Image[Q * static_cast<size_t>(Channels) + K];
					Full[At] = static_cast<uint8_t>(Round + 1);
					break;
				}
			}
		}
	}
	std::ofstream Out(To, std::ios::binary);
	Put(Out, Image);
	Put(Out, Full);
	return 0;
}

// ---------------------------------------------------------------- Pictures

struct Skin4 { int32_t J[4]; };
struct Weight4 { float W[4]; };

/** The mesh in the bind pose. Marks: ripple amount, metres along the cloth, metres across, inflate amount. */
struct Mesh
{
	std::vector<F3> P, N;
	std::vector<Skin4> J;
	std::vector<Weight4> W;
	std::vector<Weight4> Marks;
};

/** The same steps as the graphics card: bones, then the ripples of the material. World axes. */
static std::vector<F3> Deform(const Mesh& M, const Sim& S, const Quat& Rot, const Vec& Pos)
{
	const size_t Count = M.P.size();
	std::vector<F3> Out(Count * 2); // Places, then normals without the ripples.
	for (size_t I = 0; I < M.P.size(); ++I)
	{
		Vec P, N;
		for (size_t K = 0; K < 4; ++K)
		{
			const double W = static_cast<double>(M.W[I].W[K]);
			if (W <= 0) continue;
			const Move& B = S.Bones[static_cast<size_t>(M.J[I].J[K])];
			P = P + (B * Vec{M.P[I].X, M.P[I].Y, M.P[I].Z}) * W;
			N = N + (B.Rot * Vec{M.N[I].X, M.N[I].Y, M.N[I].Z}) * W;
		}
		const float* Mark = M.Marks[I].W;
		const Wave R = Ripple(Mark[1], Mark[2], static_cast<float>(S.Phase));
		P = P + N.Unit() * (static_cast<double>(R.Height * Mark[0]) * RippleSize * S.Strength + static_cast<double>(Mark[3]) * InflateSize * S.Inflate);
		P = Rot * P + Pos;
		N = Rot * N.Unit();
		Out[I] = {static_cast<float>(P.X), static_cast<float>(P.Y), static_cast<float>(P.Z)};
		Out[Count + I] = {static_cast<float>(N.X), static_cast<float>(N.Y), static_cast<float>(N.Z)};
	}
	return Out;
}

static void Write(std::ofstream& Out, const Mesh& M, const Sim& S, const RiderPose::Placed& Board, const Quat& Rot, const Vec& Pos, const Vec& Ground, const Vec& Up, const Vec& Vel)
{
	const Vec B = Rot * Board.Pos + Pos;
	const Quat Q = Rot * Board.Rot;
	Put(Out, std::vector<float>{static_cast<float>(B.X), static_cast<float>(B.Y), static_cast<float>(B.Z), static_cast<float>(Q.X), static_cast<float>(Q.Y), static_cast<float>(Q.Z), static_cast<float>(Q.W),
		static_cast<float>(Ground.X), static_cast<float>(Ground.Y), static_cast<float>(Ground.Z), static_cast<float>(Up.X), static_cast<float>(Up.Y), static_cast<float>(Up.Z),
		static_cast<float>(Vel.X), static_cast<float>(Vel.Y), static_cast<float>(Vel.Z)});
	Put(Out, Deform(M, S, Rot, Pos));
}

/** One picture. Name:km/h[:frames], for example "tuck:80" or "ride:120:48". More frames = 24 for each second. */
static bool Still(std::ofstream& Out, const Mesh& M, const std::string& Text)
{
	const size_t A = Text.find(':'), B = Text.find(':', A + 1);
	const std::string Name = Text.substr(0, A);
	const double Kmh = std::stod(Text.substr(A + 1));
	const int Frames = B == std::string::npos ? 1 : std::stoi(Text.substr(B + 1));
	State S;
	double Spin = 0;
	if (Name == "tuck") S.bTuck = true;
	else if (Name == "crouch") { S.bCrouch = true; S.Charge = 1; }
	else if (Name == "right") S.Steer = 1;
	else if (Name == "left") S.Steer = -1;
	else if (Name == "land") S.Impact = 1;
	else if (Name == "air") S.bAir = true;
	else if (Name == "spin") { S.bAir = true; S.YawRate = 1; Spin = 540; }
	else if (Name == "flip") { S.bAir = true; S.FlipRate = 1; }
	else if (Name == "bind") S.bRest = true;
	else if (Name != "ride" && Name != "push")
	{
		S.bAir = true; S.Tweak = 1;
		for (int G = 1; G < RiderSim::GrabCount; ++G) if (RiderSim::Info(static_cast<RiderSim::Grab>(G)).Name == Name) S.Style = static_cast<RiderSim::Grab>(G);
		if (S.Style == RiderSim::Grab::None) { std::fprintf(stderr, "Unknown picture: %s\n", Name.c_str()); return false; }
	}
	S.Speed = Name == "push" ? 3 : std::max(7.0, Kmh / 3.6);
	S.Fast = std::clamp(Kmh / 180, 0.0, 1.0);
	RiderPose::Mover Body1;
	Body1.Snap(S);
	Sim Wind;
	Input In;
	Body Now = RiderPose::Solve(Body1.Now);
	In.Pose = &Now;
	In.Vel = {Kmh / 3.6, 0, S.bAir ? -4.0 : 0.0};
	const int Warm = 240;
	for (int I = 0; I < Warm + Frames; ++I)
	{
		const double Dt = I < Warm ? 1.0 / 120 : 1.0 / 24;
		S.Time += Dt;
		Body1.Step(S, Dt);
		Now = Name == "bind" ? BindBody() : RiderPose::Solve(Body1.Now);
		In.Rot = RiderPose::Turn(Spin * (I - Warm) / 120.0);
		if (I == 0) Wind.Reset(In); else Wind.Step(In, Dt);
		if (I < Warm) continue;
		const Vec Pos = In.Middle - In.Rot * In.Middle + Vec{0, 0, S.bAir ? 0.5 : 0.0};
		Write(Out, M, Wind, Now[RiderPose::Board], In.Rot, Pos, {In.Vel.X * (I - Warm) / 24, 0, 0}, {0, 0, 1}, In.Vel);
	}
	return true;
}

/** Drives the real movement code down the Test Slope: carve, charge, jump, 540 Indy, landing. The same steps as SnowRiderPawn. */
static void Film(std::ofstream& Out, const Mesh& M, int& Frames)
{
	RiderSim::Rider R;
	RiderSim::Slope::Select(0);
	R = RiderSim::Rider();
	const auto& Ramp = RiderSim::Slope::Active().Ramps.front();
	const double X0 = Ramp.X - 105;
	R.Pos = {X0, Ramp.Y, RiderSim::Slope::Height(X0, Ramp.Y)};
	R.Vel = {27, 0, -27 * RiderSim::Slope::Active().Grade};
	RiderPose::Mover Mv;
	Sim Wind;
	Quat Base;
	double Time = 0, Left = 0, Landed = -1;
	bool bWasAir = false, bReady = false;
	const double Frame = 1.0 / 30;
	Frames = 0;
	for (int F = 0; F < 400; ++F)
	{
		RiderSim::Controls C;
		const double X = R.Pos.X;
		if (!R.bAir && Landed < 0)
		{
			const double Off = R.Pos.Y - Ramp.Y;
			if (X < Ramp.X - 32) C.Steer = std::sin((X - X0) / 73 * 2 * 3.14159265);
			else { C.Steer = std::clamp(-0.12 * Off - 0.05 * R.Heading, -1.0, 1.0); C.bCrouch = X < Ramp.Lip() - 2.0; }
			if (X > Ramp.X - 8 && X < Ramp.Lip()) C.SpinYaw = 1;
		}
		if (R.bAir)
		{
			// The spin takes the whole jump, with the hand on the board in the middle.
			C.SpinYaw = std::clamp((540 * std::min(1.0, (R.AirTime + 0.25) / 1.9) - R.Yaw) / 70, 0.0, 1.0);
			C.bGrabRear = R.AirTime > 0.2 && R.AirTime < 1.45;
		}
		if (Landed >= 0) C.Steer = std::clamp(0.7 * std::sin((Time - Landed) * 2.6), -1.0, 1.0);
		Left += Frame;
		while (Left >= 1.0 / 120) { R.Step(C, 1.0 / 120); Left -= 1.0 / 120; }
		Time += Frame;
		if (bWasAir && !R.bAir) { Landed = Time; std::fprintf(stderr, "Landing: %s, impact %.2f, %.1f s in the air\n", R.LastTrick.c_str(), R.Impact, R.LastAirTime); }
		bWasAir = R.bAir;

		State S;
		S.bAir = R.bAir; S.bCrouch = C.bCrouch; S.bCrash = R.CrashLeft > 0; S.bSwitch = R.bSwitch; S.Style = R.GrabNow; S.Tweak = R.Tweak;
		S.Steer = C.Steer; S.WindYaw = R.WindYaw; S.WindFlip = R.WindFlip; S.YawRate = R.YawRate / R.T.SpinRate; S.FlipRate = R.FlipRate / R.T.SpinRate;
		S.Impact = R.Impact; S.Fast = std::clamp(R.SpeedKmh() / 180, 0.0, 1.0); S.Time = Time; S.Speed = R.Vel.Size(); S.Rise = R.Vel.Z; S.Charge = R.Charge; S.AirTime = R.AirTime;
		if (R.bAir && R.Vel.Z < 0)
		{
			const double Above = R.Pos.Z - RiderSim::Slope::Height(R.Pos.X, R.Pos.Y), Closing = -RiderSim::Slope::Normal(R.Pos.X, R.Pos.Y).Dot(R.Vel);
			S.Near = std::clamp(1.4 - 4.0 * Above / std::max(Closing, 1.0), 0.0, 1.0);
		}
		if (!bReady) Mv.Snap(S); else Mv.Step(S, Frame);
		const Body Now = RiderPose::Solve(Mv.Now, Mv.Spin);

		const Vec Up = R.bAir ? Vec{RiderSim::Slope::Active().Grade * 0.6, 0, 1}.Unit() : RiderSim::Slope::Normal(R.Pos.X, R.Pos.Y);
		const Vec D{std::cos(R.Heading * RiderSim::Rad), std::sin(R.Heading * RiderSim::Rad), 0};
		const Quat Wanted = RiderPose::Limb(Up * -1.0, D - Up * D.Dot(Up));
		Base = bReady ? RiderPose::Between(Base, Wanted, 1 - std::exp(-(R.bAir ? 5 : 22) * Frame)) : Wanted;
		const Quat Rot = Base * RiderPose::Bend(R.Flip) * RiderPose::Turn(R.Yaw + R.SlideYaw + (R.bSwitch ? 180 : 0));
		Input In;
		In.Pose = &Now; In.Rot = Rot; In.Vel = R.Vel;
		if (!bReady) Wind.Reset(In); else Wind.Step(In, Frame);
		bReady = true;
		const Vec Pos = Base * In.Middle - Rot * In.Middle;
		const double Ground = RiderSim::Slope::Height(R.Pos.X, R.Pos.Y);
		Write(Out, M, Wind, Now[RiderPose::Board], Rot, Pos, {R.Pos.X, R.Pos.Y, R.Pos.Z - Ground}, RiderSim::Slope::Normal(R.Pos.X, R.Pos.Y), R.Vel);
		++Frames;
		if (Landed >= 0 && Time > Landed + 2.2) break;
	}
}

static int Shots(int Count, char** Args)
{
	std::ifstream In(Args[2], std::ios::binary);
	const size_t N = static_cast<size_t>(One<int32_t>(In));
	Mesh M;
	M.P = Get<F3>(In, N); M.N = Get<F3>(In, N); M.J = Get<Skin4>(In, N); M.W = Get<Weight4>(In, N); M.Marks = Get<Weight4>(In, N);
	if (!In) return 1;
	std::ofstream Out(Args[3], std::ios::binary);
	for (int I = 4; I < Count; ++I)
	{
		int Frames = 1;
		if (std::string(Args[I]) == "film") { Film(Out, M, Frames); std::printf("%d\n", Frames); }
		else if (!Still(Out, M, Args[I])) return 1;
	}
	return 0;
}

int main(int Count, char** Args)
{
	const std::string What = Count > 1 ? Args[1] : "";
	if (What == "bones") return Bones();
	if (What == "drape" && Count > 3) return Drape(Args[2], Args[3]);
	if (What == "bake" && Count > 3) return Bake(Args[2], Args[3]);
	if (What == "shots" && Count > 4) return Shots(Count, Args);
	std::fprintf(stderr, "Use: rider_tool bones | drape IN OUT | bake IN OUT | shots MESH OUT SCENE...\n");
	return 1;
}
