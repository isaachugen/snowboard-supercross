#pragma once

// Plays the stems and the short sounds of the music, exact to one sample. Plain C++ with no Unreal types.
// MusicPlayer.cpp uses it in the game, and Tools/music_demo.cpp uses the same code to write a file.

#include "MusicMix.h"

#include <cstring>

namespace MusicMix
{
constexpr int Rate = 48000;

/** Sound in memory: left, right, left, right. */
struct Clip
{
	std::vector<std::int16_t> Data;
	std::int64_t Frames() const { return static_cast<std::int64_t>(Data.size() / 2); }
};

/** Reads a WAV file with 16 bits at 48 kHz, one or two channels. Returns false if it is another kind. */
inline bool ReadWav(const std::uint8_t* Bytes, size_t Size, Clip& Out)
{
	const auto Number = [&](size_t At, int Count)
	{
		std::uint32_t Value = 0;
		for (int I = 0; I < Count; ++I) Value |= static_cast<std::uint32_t>(Bytes[At + static_cast<size_t>(I)]) << (8 * I);
		return Value;
	};
	if (Size < 12 || std::memcmp(Bytes, "RIFF", 4) != 0 || std::memcmp(Bytes + 8, "WAVE", 4) != 0) return false;
	std::uint32_t Channels = 0;
	for (size_t At = 12; At + 8 <= Size;)
	{
		const size_t Length = Number(At + 4, 4), Body = At + 8;
		if (std::memcmp(Bytes + At, "fmt ", 4) == 0)
		{
			if (Length < 16 || Body + 16 > Size) return false;
			Channels = Number(Body + 2, 2);
			if (Channels < 1 || Channels > 2 || Number(Body + 4, 4) != static_cast<std::uint32_t>(Rate) || Number(Body + 14, 2) != 16) return false;
		}
		else if (std::memcmp(Bytes + At, "data", 4) == 0)
		{
			if (Channels == 0) return false;
			const size_t Frames = std::min(Length, Size - Body) / (2 * Channels);
			Out.Data.resize(Frames * 2);
			for (size_t I = 0; I < Frames; ++I)
				for (size_t C = 0; C < 2; ++C)
					Out.Data[2 * I + C] = static_cast<std::int16_t>(Number(Body + 2 * (I * Channels + (Channels == 2 ? C : 0)), 2));
			return Frames > 0;
		}
		At = Body + Length + Length % 2;
	}
	return false;
}

/** All sounds of one track. */
struct Bank
{
	double Bpm = 96;
	std::array<Clip, StemCount> Stems;
	std::array<Clip, static_cast<size_t>(ShotCount)> Shots;

	double BeatFrames() const { return 60.0 * Rate / Bpm; }

	/** All stems must have the same length, and it must be a whole number of bars. */
	bool IsGood() const
	{
		const std::int64_t Length = Stems[0].Frames(), Bar = std::llround(4 * BeatFrames());
		for (const Clip& S : Stems) if (S.Frames() != Length) return false;
		return Length > 0 && Length % Bar == 0;
	}
};

class Mixer
{
public:
	double Volume = 1.0;

	explicit Mixer(const Bank& From) : Sounds(&From) {}

	/** Beats since the start, at the point where the next sound is made. */
	double Beat() const { return static_cast<double>(Clock) / Sounds->BeatFrames(); }

	void SetLevels(const Levels& Strength, double CutHz)
	{
		Want = Strength;
		WantCut = CutHz;
	}

	void Do(const Command& C)
	{
		const std::int64_t From = std::max(Clock, Frame(C.From));
		switch (C.Do)
		{
		case Command::Kind::Play:
		{
			// A late order starts inside its sound, so that the rhythm stays.
			const std::int64_t Late = Clock - Frame(C.From);
			const std::int64_t Skip = Frame(C.Skip) + (Info(C.What).Beats > 1 && Late > 0 ? Late : 0);
			Voices.push_back({C.What, From, Skip, INT64_MAX, C.Gain});
			break;
		}
		case Command::Kind::Duck:
			Ducks.push_back({From, Frame(C.To), C.Level});
			break;
		case Command::Kind::StopRail:
			for (Voice& V : Voices) if (Info(V.What).Where == Layer::Rail) V.End = std::min(V.End, From);
			break;
		case Command::Kind::StopAll:
			for (Voice& V : Voices) V.End = std::min(V.End, From);
			for (Window& W : Ducks) W.To = std::min(W.To, From);
			break;
		}
	}

	/** Makes the next sound. Out has 2 * Frames values. */
	void Render(std::int16_t* Out, int Frames)
	{
		for (int I = 0; I < Frames; ++I)
		{
			if (Ready == Size) Block();
			for (size_t C = 0; C < 2; ++C)
			{
				const double X = std::clamp(Done[2 * Ready + C] * 32767.0, -32768.0, 32767.0);
				*Out++ = static_cast<std::int16_t>(std::lround(X));
			}
			++Ready;
		}
	}

	/** How many short sounds play now. */
	int Playing() const
	{
		return static_cast<int>(std::count_if(Voices.begin(), Voices.end(), [this](const Voice& V) { return V.From <= Clock; }));
	}

private:
	static constexpr size_t Size = 64;            // Samples in one step of the limiter.
	static constexpr double Ceiling = 0.83;       // -1.6 dB, so that the wave between two samples also stays below -1 dB.
	static constexpr double Edge = 0.004 * Rate;  // Length of a cut, so that it does not click.

	struct Voice { Shot What; std::int64_t From; std::int64_t Skip; std::int64_t End; double Gain; };
	struct Window { std::int64_t From; std::int64_t To; Levels Strength; };

	const Bank* Sounds;
	std::int64_t Clock = 0;
	std::vector<Voice> Voices;
	std::vector<Window> Ducks;
	Levels Want{}, Now{};
	double WantCut = 20000, Cut = 20000;
	std::array<std::array<double, 4>, 2> Memory{}; // Of the low-pass, for each side.
	std::array<double, 2 * Size> Coming{}, Done{};
	size_t Ready = Size;
	double Need = 1, Gain = 1;

	std::int64_t Frame(double Beats) const { return std::llround(Beats * Sounds->BeatFrames()); }

	/** 1 before From and after To, Low between them, with short soft edges inside. */
	static double Inside(const Window& W, std::int64_t At, double Low)
	{
		const double In = std::clamp(static_cast<double>(At - W.From) / Edge, 0.0, 1.0);
		const double Back = std::clamp(static_cast<double>(At - W.To) / Edge + 1.0, 0.0, 1.0);
		return 1.0 + (Low - 1.0) * In * (1.0 - Back);
	}

	/** Two filters in a row. Open, it does nothing. */
	double LowPass(size_t Side, double X, double G)
	{
		if (G <= 0) return X;
		for (size_t Stage = 0; Stage < 2; ++Stage)
		{
			const double K = Stage == 0 ? 1.848 : 0.765; // Butterworth, fourth order.
			double& A = Memory[Side][2 * Stage];
			double& B = Memory[Side][2 * Stage + 1];
			const double High = (X - (G + K) * A - B) / (1.0 + G * (G + K));
			const double Band = G * High + A;
			A = G * High + Band;
			const double Low = G * Band + B;
			B = G * Band + Low;
			X = Low;
		}
		return X;
	}

	void Block()
	{
		std::array<double, 2 * Size> Mix{};
		const std::int64_t Length = Sounds->Stems[0].Frames();
		constexpr double Scale = 1.0 / 32768.0;
		// The filter is always on below 18 kHz. Above, it opens fully, and the change is too high to hear.
		Cut *= std::pow(WantCut / Cut, 1.0 - std::exp(-static_cast<double>(Size) / (0.008 * Rate)));
		const double G = Cut > 19000 ? 0.0 : std::tan(3.14159265358979 * Cut / Rate);
		for (size_t I = 0; I < Size; ++I)
		{
			const std::int64_t At = Clock + static_cast<std::int64_t>(I);
			std::array<double, 2> X{};
			for (size_t S = 0; S < static_cast<size_t>(StemCount); ++S)
			{
				Now[S] += (Want[S] - Now[S]) * (1.0 / (0.010 * Rate)); // Game frames must not make steps.
				double Strength = Now[S];
				for (const Window& W : Ducks) Strength *= Inside(W, At, W.Strength[S]);
				if (Strength < 1e-5) continue;
				const std::int16_t* From = &Sounds->Stems[S].Data[static_cast<size_t>(2 * (At % Length))];
				X[0] += From[0] * Scale * Strength;
				X[1] += From[1] * Scale * Strength;
			}
			Mix[2 * I] = LowPass(0, X[0], G);
			Mix[2 * I + 1] = LowPass(1, X[1], G);
		}
		for (const Voice& V : Voices)
		{
			const Clip& Sound = Sounds->Shots[static_cast<size_t>(V.What)];
			for (size_t I = 0; I < Size; ++I)
			{
				const std::int64_t At = Clock + static_cast<std::int64_t>(I), Place = At - V.From + V.Skip;
				if (At < V.From || Place >= Sound.Frames() || At >= V.End) continue;
				double Strength = V.Gain * Scale;
				if (V.Skip > 0) Strength *= std::min(1.0, static_cast<double>(At - V.From) / Edge);
				if (V.End != INT64_MAX) Strength *= std::min(1.0, static_cast<double>(V.End - At) / Edge);
				Mix[2 * I] += Sound.Data[static_cast<size_t>(2 * Place)] * Strength;
				Mix[2 * I + 1] += Sound.Data[static_cast<size_t>(2 * Place + 1)] * Strength;
			}
		}
		Clock += static_cast<std::int64_t>(Size);
		std::erase_if(Voices, [this](const Voice& V) { return Clock >= V.End || Clock - V.From + V.Skip >= Sounds->Shots[static_cast<size_t>(V.What)].Frames(); });
		std::erase_if(Ducks, [this](const Window& W) { return Clock >= W.To; });

		// The limiter looks one block ahead. The gain at both ends of a block is low enough for its peak.
		double Peak = 1e-9;
		for (double& X : Mix)
		{
			X *= Volume;
			Peak = std::max(Peak, std::abs(X));
		}
		const double NextNeed = std::min(1.0, Ceiling / Peak);
		const double Before = Gain;
		const double Back = 1.0 - (1.0 - Gain) * std::exp(-static_cast<double>(Size) / (0.09 * Rate));
		Gain = std::min({Need, NextNeed, Back});
		for (size_t I = 0; I < Size; ++I)
		{
			const double Mid = Before + (Gain - Before) * static_cast<double>(I) / static_cast<double>(Size);
			Done[2 * I] = Coming[2 * I] * Mid;
			Done[2 * I + 1] = Coming[2 * I + 1] * Mid;
		}
		Coming = Mix;
		Need = NextNeed;
		Ready = 0;
	}
};
}
