#pragma once

// Decides what the music does: how loud each stem is, and which short sounds start on which beat.
// Plain C++ with no Unreal types, so that Tests/MusicTest.cpp can test it. MusicMixer.h makes the sound.
// All times are in beats from the start of the music. A bar has 4 beats, and bar lines are at 0, 4, 8 and so on.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <utility>
#include <vector>

namespace MusicMix
{
constexpr int StemCount = 4;
enum Stem { Base, Melody, Energy, Full };
inline const char* StemName(int Index)
{
	constexpr const char* Names[StemCount] = {"base", "melody", "energy", "rush"};
	return Names[Index];
}

/** Art/make_music.py makes these tracks. The names are folders in Art/music. */
struct Track { const char* Name; const char* Title; double Bpm; int Bars; };
constexpr std::array<Track, 4> Tracks{{
	{"timber", "Timber Bounce", 115.2, 32},
	{"vault", "Blue Vault", 112.5, 32},
	{"stone", "Stone Breaker", 112.5, 40},
	{"lantern", "Lantern Glide", 120.0, 32},
}};

/** The track of a course in Course.h: 0 = Test Slope, 1 = Larch Run, 2 = Blue Hollow, 3 = Hammer Ridge, 4 = Lantern Cirque. */
inline int TrackOfCourse(int Course) { return Course <= 1 ? 0 : (Course - 1) % static_cast<int>(Tracks.size()); }

enum class Shot
{
	Scratch0, Scratch1, Scratch2, Scratch3, Scratch4, Scratch5, Scratch6, Scratch7, Scratch8, Scratch9,
	Long0, Long1, Long2, Rail0, Rail1,
	Fill1A, Fill1B, Fill2A, Fill2B, Fill2C, Fill4A, Fill4B, Solo2, Solo4,
	HornA, HornB, HornHit, Organ, Guitar,
	Riser, Backspin, PowerDown, Impact, Thump, Finish, Count
};
constexpr int ShotCount = static_cast<int>(Shot::Count);

/** Two sounds of the same layer never play at the same time. */
enum class Layer { Drums, Lead, Rail, Rise, Hit, Stop };

struct ShotInfo { const char* Name; double Beats; Layer Where; };

inline const ShotInfo& Info(Shot What)
{
	static constexpr std::array<ShotInfo, static_cast<size_t>(ShotCount)> Data{{
		{"scratch_0", 1, Layer::Lead}, {"scratch_1", 1, Layer::Lead}, {"scratch_2", 1, Layer::Lead}, {"scratch_3", 1, Layer::Lead}, {"scratch_4", 1, Layer::Lead},
		{"scratch_5", 1, Layer::Lead}, {"scratch_6", 1, Layer::Lead}, {"scratch_7", 1, Layer::Lead}, {"scratch_8", 1, Layer::Lead}, {"scratch_9", 1, Layer::Lead},
		{"long_0", 4, Layer::Lead}, {"long_1", 4, Layer::Lead}, {"long_2", 4, Layer::Lead}, {"rail_0", 4, Layer::Rail}, {"rail_1", 4, Layer::Rail},
		{"fill1_a", 1, Layer::Drums}, {"fill1_b", 1, Layer::Drums}, {"fill2_a", 2, Layer::Drums}, {"fill2_b", 2, Layer::Drums}, {"fill2_c", 2, Layer::Drums},
		{"fill4_a", 4, Layer::Drums}, {"fill4_b", 4, Layer::Drums}, {"solo2", 8, Layer::Drums}, {"solo4", 16, Layer::Drums},
		{"horn_a", 2, Layer::Lead}, {"horn_b", 3, Layer::Lead}, {"horn_hit", 1, Layer::Lead}, {"organ", 2, Layer::Lead}, {"guitar", 2, Layer::Lead},
		{"riser", 4, Layer::Rise}, {"backspin", 2, Layer::Lead}, {"powerdown", 4, Layer::Stop}, {"impact", 4, Layer::Hit}, {"thump", 1, Layer::Hit}, {"finish", 8, Layer::Stop},
	}};
	return Data[static_cast<size_t>(What)];
}

/** What the music must know about one rider. */
struct Input
{
	double Time = 0;          // Of the run. It goes back when the run starts again.
	int TrickCount = 0;
	int LastPoints = 0;
	int Combo = 0;
	int ComboPoints = 0;
	bool bAir = false;
	bool bRail = false;
	double AirTime = 0;
	double LastAirTime = 0;
	double Boost = 0;
	bool bRush = false;
	int Crashes = 0;
	bool bFinished = false;
};

/** Reads a RiderSim::Rider. */
template <class RiderType>
Input Read(const RiderType& R)
{
	Input I;
	I.Time = R.Time;
	I.TrickCount = R.TrickCount;
	I.LastPoints = R.LastPoints;
	I.Combo = R.Combo;
	I.ComboPoints = R.ComboPoints;
	I.bAir = R.bAir;
	I.bRail = R.Rail >= 0;
	I.AirTime = R.bAir ? R.AirTime : 0.0;
	I.LastAirTime = R.LastAirTime;
	I.Boost = R.Boost;
	I.bRush = R.bRush;
	I.Crashes = R.Crashes;
	I.bFinished = R.bFinished;
	return I;
}

using Levels = std::array<double, StemCount>;

/** An order for the mixer. */
struct Command
{
	enum class Kind
	{
		Play,    // Starts What at From. Skip: beats at the start of the sound that do not play.
		Duck,    // From From to To, each stem has at most the strength Level. The edges are exact.
		StopRail, // Ends the rail sound at From.
		StopAll  // Ends all sounds and all ducks now, also those that did not start.
	};
	Kind Do = Kind::Play;
	Shot What = Shot::Count;
	double From = 0;
	double To = 0;
	double Skip = 0;
	double Gain = 1;
	Levels Level{1, 1, 1, 1};
};

/** All values that change how the music reacts. */
struct Rules
{
	double Lead = 0.06;        // Seconds that a sound needs before it can start.
	double BigTrick = 500;     // From this number of points: a fill and an answer of the instruments.
	double BigAir = 0.75;      // Seconds in the air before the music gets thin.
	double Drop = 1.3;         // From this air time, a landing has a deep impact.
	int MaxStarts = 4;         // At most this many sounds start in one bar of time. Crash and finish are always permitted.
	int SoloPoints = 4000;     // A combo with this many points gets a solo before its fifth trick.
	double SoloRest = 16;      // Beats between the end of a solo and the next one.
	double FadeUp = 0.35;      // Seconds.
	double FadeDown = 1.6;
	double ThinCut = 620;      // Low-pass in a big air, Hz.
	double OpenCut = 20000;
};

/** One music for the whole screen. Give it all local riders in each frame. */
class Director
{
public:
	Rules R;

	explicit Director(std::uint32_t Seed = 1) : State(Seed * 2654435761u + 77u) {}

	/** Now: beats since the start of the music. The orders of this frame are added to Out. */
	void Update(double Now, double Bpm, const std::vector<Input>& Riders, std::vector<Command>& Out)
	{
		const double Dt = std::clamp((Now - LastNow) * 60.0 / Bpm, 0.0, 0.25);
		LastNow = Now;
		LeadBeats = R.Lead * Bpm / 60.0;
		if (Riders.empty()) return;
		if (Before.size() != Riders.size()) Before = Riders;

		size_t Best = 0;
		for (size_t I = 1; I < Riders.size(); ++I)
		{
			const auto Rank = [&](size_t K) { return Riders[K].Combo * 100000.0 + Riders[K].ComboPoints + (Riders[K].bRush ? 50000.0 : 0.0) - (Riders[K].bFinished ? 1e9 : 0.0); };
			if (Rank(I) > Rank(Best)) Best = I;
		}
		for (size_t I = 0; I < Riders.size(); ++I) One(Now, Riders[I], Before[I], I == Best, Riders, Out);
		const Input& Top = Riders[Best];
		Solo(Now, Top, Out);
		Rise(Now, Top, Out);
		Grind(Now, Top, Out);
		Fade(Now, Top, Dt);
		Before = Riders;
	}

	/** Smooth strength of each stem, 0 to 1. The mixer adds the ducks. */
	const Levels& Now() const { return Level; }
	double Cutoff() const { return Cut; }

	/** The first point of the grid that a sound can still reach. */
	double Next(double Beat, double Grid) const { return std::ceil((Beat + LeadBeats) / Grid - 1e-9) * Grid; }

private:
	std::uint32_t State;
	std::vector<Input> Before;
	std::vector<double> Starts;                             // Of the last bar, for the density.
	std::array<double, 6> BusyTo{-1, -1, -1, -1, -1, -1};   // The end of the last sound in each layer.
	std::array<bool, static_cast<size_t>(ShotCount)> Fresh{}; // The last sound of each group in Pick().
	Shot LastShot = Shot::Count;
	Levels Level{0.0, 0.0, 0.0, 0.0};
	double Cut = 20000;
	double LastNow = 0, LeadBeats = 0.1;
	double OpenAt = -1;       // The low-pass stays until this beat after a landing.
	double SoloFrom = -1, SoloTo = -100;
	int SoloWanted = 0;       // Bars of the solo that waits, or 0.
	bool bGrinding = false;
	double RailFrom = 0;
	double RestTo = -1;       // After a crash or the finish: no short sounds before this beat.
	bool bOver = false;
	double RiseTo = -100;

	std::uint32_t Random()
	{
		State ^= State << 13;
		State ^= State >> 17;
		State ^= State << 5;
		return State;
	}

	/** One of these sounds, but not the one that played the last time. Used() marks it when it plays. */
	Shot Pick(std::initializer_list<Shot> From)
	{
		std::array<Shot, 12> Left{};
		size_t Count = 0;
		for (const Shot S : From) if (!Fresh[static_cast<size_t>(S)]) Left[Count++] = S;
		return Left[Random() % Count];
	}

	void Used(Shot What)
	{
		for (const auto& [First, Last] : {std::pair{Shot::Scratch0, Shot::Scratch9}, std::pair{Shot::Long0, Shot::Long2}, std::pair{Shot::Rail0, Shot::Rail1},
			std::pair{Shot::Fill1A, Shot::Fill1B}, std::pair{Shot::Fill2A, Shot::Fill2C}, std::pair{Shot::Fill4A, Shot::Fill4B}, std::pair{Shot::HornA, Shot::Guitar}})
			if (What >= First && What <= Last)
				for (int I = static_cast<int>(First); I <= static_cast<int>(Last); ++I) Fresh[static_cast<size_t>(I)] = I == static_cast<int>(What);
	}

	static size_t Slot(Layer Where) { return static_cast<size_t>(Where); }

	/** True if the sound can start: the layer is free, no solo plays, and there is not too much at this moment. */
	bool Free(Shot What, double From) const
	{
		const ShotInfo& Data = Info(What);
		if (What == LastShot && Data.Where != Layer::Hit) return false;
		const double To = From + Data.Beats;
		if (From < RestTo || BusyTo[Slot(Data.Where)] > From + 1e-9) return false;
		if (Data.Where != Layer::Hit && From < SoloTo - 1e-9 && To > SoloFrom + 1e-9) return false;
		return std::count_if(Starts.begin(), Starts.end(), [From](double S) { return std::abs(S - From) < 4.0 - 1e-9; }) < R.MaxStarts;
	}

	void Play(std::vector<Command>& Out, Shot What, double From, double Gain = 1.0, double Skip = 0.0)
	{
		Command C;
		C.What = What;
		C.From = From;
		C.Skip = Skip;
		C.Gain = Gain;
		Out.push_back(C);
		BusyTo[Slot(Info(What).Where)] = From + Info(What).Beats - Skip;
		Starts.push_back(From);
		Used(What);
		if (Info(What).Where != Layer::Rail && Info(What).Where != Layer::Hit) LastShot = What;
	}

	static void Duck(std::vector<Command>& Out, double From, double To, const Levels& Strength)
	{
		Command C;
		C.Do = Command::Kind::Duck;
		C.From = From;
		C.To = To;
		C.Level = Strength;
		Out.push_back(C);
	}

	static void Simple(std::vector<Command>& Out, Command::Kind Do, double From)
	{
		Command C;
		C.Do = Do;
		C.From = From;
		Out.push_back(C);
	}

	/** Ends everything, for a crash and for the finish. */
	void Clear(double Beat, std::vector<Command>& Out)
	{
		Simple(Out, Command::Kind::StopAll, Beat);
		BusyTo.fill(-1);
		SoloFrom = -1;
		SoloTo = std::min(SoloTo, Beat);
		SoloWanted = 0;
		RiseTo = -100;
		bGrinding = false;
		OpenAt = Beat;
	}

	/** The events of one rider. */
	void One(double Beat, const Input& I, const Input& Old, bool bTop, const std::vector<Input>& All, std::vector<Command>& Out)
	{
		Starts.erase(std::remove_if(Starts.begin(), Starts.end(), [Beat](double S) { return S < Beat - 8; }), Starts.end());
		if (I.Time < Old.Time - 1e-9 || I.TrickCount < Old.TrickCount) // A new run.
		{
			if (bOver && bTop) { Clear(Beat, Out); RestTo = -1; }
			bOver = false;
			return;
		}
		if (I.Crashes > Old.Crashes)
		{
			// With more riders, the music goes on for a rider who has a combo.
			const bool bOther = std::any_of(All.begin(), All.end(), [&I](const Input& X) { return &X != &I && X.Combo > 0; });
			if (bOther || bOver) return;
			Clear(Beat, Out);
			Play(Out, Shot::PowerDown, Beat);
			// The record needs a moment to stop. Then the music starts again exactly on a bar.
			RestTo = Next(Beat + 2.0, 4.0);
			Duck(Out, Beat, RestTo, {0, 0, 0, 0});
			return;
		}
		if (I.bFinished && !Old.bFinished)
		{
			if (bOver || !std::all_of(All.begin(), All.end(), [](const Input& X) { return X.bFinished; })) return;
			bOver = true;
			const double From = Next(Beat, 1.0);
			Clear(Beat, Out);
			Play(Out, Shot::Finish, From);
			RestTo = std::ceil((From + 6) / 4 - 1e-9) * 4;
			Duck(Out, From, RestTo, {0, 0, 0, 0});
			return;
		}
		if (bOver) return;
		if (Old.bAir && !I.bAir && bTop)
		{
			// The drop. A sixteenth is short enough for the eye, and it is still in the rhythm.
			OpenAt = Next(Beat, 0.25);
			const Shot Deep = I.LastAirTime >= R.Drop ? Shot::Impact : Shot::Thump;
			if (I.LastAirTime >= R.BigAir && !I.bRail && Free(Deep, OpenAt)) Play(Out, Deep, OpenAt, Deep == Shot::Impact ? 0.9 : 0.8);
		}
		if (I.TrickCount > Old.TrickCount) Trick(Beat, I, Old, Out);
		if (I.bRush && !Old.bRush && bTop)
		{
			const double From = Next(Beat, 1.0);
			if (Free(Shot::HornHit, From)) Play(Out, Shot::HornHit, From);
		}
		// The combo is counted: the record runs back, and the calm groove returns.
		if (Old.Combo >= 4 && I.Combo == 0 && bTop)
		{
			SoloWanted = 0;
			double From = Next(Beat, 4.0) - 2.0;
			if (From < Beat + LeadBeats) From += 4.0;
			if (Free(Shot::Backspin, From))
			{
				Play(Out, Shot::Backspin, From, 0.95);
				Duck(Out, From, From + 2.0, {0.12, 0, 0, 0});
			}
		}
	}

	void Trick(double Beat, const Input& I, const Input& Old, std::vector<Command>& Out)
	{
		const auto Passed = [&](int Step) { return Old.Combo < Step && I.Combo >= Step; };
		const bool bBig = I.LastPoints >= R.BigTrick;
		// Many points count as much as many tricks.
		if (Passed(5) || (Old.ComboPoints < R.SoloPoints && I.ComboPoints >= R.SoloPoints && I.Combo >= 3)) SoloWanted = std::max(SoloWanted, 2);
		if (Passed(8) || (I.Combo > 8 && I.Combo % 6 == 0 && I.Combo != Old.Combo)) SoloWanted = 4;
		if (SoloWanted > 0 && Next(Beat, 4.0) >= SoloTo + R.SoloRest) return Lift(Beat, Out);
		if (Passed(3))
		{
			const double From = Next(Beat, 1.0);
			const Shot What = Pick({Shot::Long0, Shot::Long1, Shot::Long2});
			if (Free(What, From))
			{
				Play(Out, What, From, 0.95);
				Duck(Out, From, From + 4.0, {1, 0.45, 0.6, 0.6});
				if (bBig) Fill(From + 3.0, Out);
				return;
			}
		}
		if (bBig)
		{
			const double From = Next(Beat, 1.0);
			Fill(From, Out);
			const Shot What = Pick({Shot::HornA, Shot::HornB, Shot::Organ, Shot::Guitar});
			if (Free(What, From))
			{
				Play(Out, What, From, 0.95);
				Duck(Out, From, From + Info(What).Beats, {1, 0.35, 0.7, 0.7});
			}
			return;
		}
		const double From = Next(Beat, 0.5);
		const Shot What = Pick({Shot::Scratch0, Shot::Scratch1, Shot::Scratch2, Shot::Scratch3, Shot::Scratch4,
			Shot::Scratch5, Shot::Scratch6, Shot::Scratch7, Shot::Scratch8, Shot::Scratch9});
		if (Free(What, From)) Play(Out, What, From, 0.9);
	}

	/** A drum fill. It ends on a strong beat, so its length follows from its start. */
	void Fill(double From, std::vector<Command>& Out)
	{
		const double Left = 4.0 - std::fmod(From, 4.0);
		const Shot What = Left > 3.5 ? Pick({Shot::Fill4A, Shot::Fill4B}) : Left > 1.5 && Left < 2.5 ? Pick({Shot::Fill2A, Shot::Fill2B, Shot::Fill2C}) : Pick({Shot::Fill1A, Shot::Fill1B});
		if (!Free(What, From)) return;
		Play(Out, What, From, 0.9);
		Duck(Out, From, From + Info(What).Beats, {0.4, 0.8, 0.5, 0.5});
	}

	/** Leads from a landing to the bar line where the solo starts. */
	void Lift(double Beat, std::vector<Command>& Out)
	{
		const double Bar = Next(Beat, 4.0), Length = std::min(2.0, Bar - Next(Beat, 1.0));
		if (Length < 0.5) return;
		const Shot What = Length > 1.5 ? Pick({Shot::Fill2A, Shot::Fill2B, Shot::Fill2C}) : Pick({Shot::Fill1A, Shot::Fill1B});
		if (!Free(What, Bar - Length)) return;
		Play(Out, What, Bar - Length, 0.9);
		Duck(Out, Bar - Length, Bar, {0.4, 0.8, 0.5, 0.5});
	}

	/** Starts the solo that waits. All stems stop for its length and are back exactly on the bar. */
	void Solo(double Beat, const Input& Top, std::vector<Command>& Out)
	{
		if (SoloWanted == 0) return;
		if (Top.Combo < 3 || bOver) { SoloWanted = 0; return; }
		const double From = Next(Beat, 4.0);
		if (From > Beat + 1.0 || From < RestTo) return; // It is decided one beat before, so that a crash can still stop it.
		if (From < SoloTo + R.SoloRest) return;
		const Shot What = SoloWanted >= 4 ? Shot::Solo4 : Shot::Solo2;
		SoloWanted = 0;
		// A long scratch or a horn that still plays ends at the bar line.
		if (BusyTo[Slot(Layer::Lead)] > From || BusyTo[Slot(Layer::Drums)] > From || BusyTo[Slot(Layer::Rise)] > From) Simple(Out, Command::Kind::StopAll, From);
		SoloFrom = From;
		SoloTo = From + Info(What).Beats;
		BusyTo[Slot(Layer::Lead)] = std::min(BusyTo[Slot(Layer::Lead)], From);
		Play(Out, What, From);
		Duck(Out, From, SoloTo, {0, 0, 0, 0});
		if (bGrinding) { Simple(Out, Command::Kind::StopRail, From); bGrinding = false; }
	}

	/** The meter is almost full: a sound that rises to the next bar line. */
	void Rise(double Beat, const Input& Top, std::vector<Command>& Out)
	{
		if (bOver || Top.bRush || Top.Boost < 0.85 || Top.Combo < 2 || Beat < RiseTo + 32) return;
		const double From = Next(Beat, 4.0);
		if (From > Beat + 1.0 || !Free(Shot::Riser, From)) return;
		Play(Out, Shot::Riser, From, 0.8);
		RiseTo = From + 4;
	}

	/** On a rail, hats and a cut record play until the board leaves the rail. */
	void Grind(double Beat, const Input& Top, std::vector<Command>& Out)
	{
		if (bGrinding && !Top.bRail)
		{
			const double End = std::max(Next(Beat, 0.5), RailFrom + 0.5);
			Simple(Out, Command::Kind::StopRail, End);
			BusyTo[Slot(Layer::Rail)] = End;
			bGrinding = false;
		}
		if (!Top.bRail || bOver) return;
		const double Edge = bGrinding ? BusyTo[Slot(Layer::Rail)] : Next(Beat, 0.5);
		if (bGrinding && Edge > Beat + 0.5) return;
		const double Skip = std::fmod(Edge, 4.0); // The pattern belongs to the bar.
		if (Edge < RestTo || BusyTo[Slot(Layer::Rail)] > Edge + 1e-9 || (Edge < SoloTo && Edge + 4 - Skip > SoloFrom && SoloFrom >= 0)) return;
		const Shot What = Pick({Shot::Rail0, Shot::Rail1});
		Play(Out, What, Edge, 0.75, Skip);
		if (!bGrinding) RailFrom = Edge;
		bGrinding = true;
	}

	void Fade(double Beat, const Input& Top, double Dt)
	{
		const double Hot = std::max(0.0, (Top.Boost - 0.45) / 0.55);
		const bool bThin = Top.bAir && Top.AirTime > R.BigAir;
		if (bThin) OpenAt = 1e18;
		else if (OpenAt > 1e17) OpenAt = Beat;
		const bool bClosed = bThin || Beat < OpenAt;
		Levels Want{1.0, 0.72, 0.0, 0.0};
		if (bOver) Want = {0.7, 0.6, 0.0, 0.0};
		else
		{
			Want[Melody] = std::min(1.0, 0.72 + 0.14 * Top.Combo + 0.2 * Hot);
			Want[Energy] = std::clamp(0.35 * Top.Combo + (Top.bRail ? 0.4 : 0.0) + 0.5 * Hot, 0.0, 1.0);
			Want[Full] = Top.bRush ? 1.0 : std::clamp((Top.Combo - 4) * 0.2, 0.0, 0.7);
			if (Top.bRush) Want[Melody] = Want[Energy] = 1.0;
			if (bClosed) Want = {0.85, Want[Melody], 0.35 * Want[Energy], 0.0};
		}
		for (size_t I = 0; I < Level.size(); ++I)
		{
			const double Seconds = Want[I] > Level[I] ? (Beat < OpenAt + 1 && !bClosed ? 0.05 : R.FadeUp) : (bClosed ? 0.3 : R.FadeDown);
			Level[I] += (Want[I] - Level[I]) * (1.0 - std::exp(-Dt / Seconds));
			Level[I] = std::clamp(Level[I], 0.0, 1.0);
		}
		// The ear hears frequency as a ratio, so the filter moves by a ratio.
		const double Aim = std::log(bClosed ? R.ThinCut : R.OpenCut), Speed = bClosed ? 0.35 : 0.03;
		Cut = std::exp(std::log(Cut) + (Aim - std::log(Cut)) * (1.0 - std::exp(-Dt / Speed)));
	}
};
}
