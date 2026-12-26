// Tests what the music does (MusicMix.h) and the sound engine (MusicMixer.h), also with real rides.

#include "../Source/SnowboardSupercross/MusicMixer.h"
#include "../Tools/MusicRide.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <memory>

using namespace MusicMix;
using Kind = Command::Kind;

static int Failures = 0;
#define CHECK(X) do { if (!(X)) { ++Failures; std::printf("FAIL line %d: %s\n", __LINE__, #X); } } while (0)

static bool OnGrid(double Beat, double Grid) { return std::abs(Beat / Grid - std::round(Beat / Grid)) < 1e-6; }

/** Moves the time forward, and examines each order. */
struct Bench
{
	Director Mind;
	double Bpm;
	double Beat = 0, Fps = 60;
	std::vector<Input> Riders;
	std::vector<Command> All;
	std::vector<double> At; // The beat of each order.

	explicit Bench(std::uint32_t Seed = 1, double Speed = 96, size_t Players = 1) : Mind(Seed), Bpm(Speed), Riders(Players) {}

	void Tick()
	{
		std::vector<Command> Now;
		Mind.Update(Beat, Bpm, Riders, Now);
		for (const Command& C : Now) { All.push_back(C); At.push_back(Beat); }
		for (double L : Mind.Now()) CHECK(L >= 0 && L <= 1 && std::isfinite(L));
		CHECK(Mind.Cutoff() > 300 && Mind.Cutoff() < 20001);
		const double Seconds = 1 / Fps;
		Beat += Seconds * Bpm / 60;
		for (Input& I : Riders)
		{
			if (!I.bFinished) I.Time += Seconds;
			I.AirTime = I.bAir ? I.AirTime + Seconds : 0;
		}
	}
	void Run(double Beats) { for (const double To = Beat + Beats; Beat < To;) Tick(); }
	void Land(int Points, size_t K = 0)
	{
		Input& I = Riders[K];
		I.bAir = false;
		I.LastAirTime = std::max(0.5, I.AirTime);
		if (Points <= 0) return;
		I.LastPoints = Points;
		++I.TrickCount;
		++I.Combo;
		I.ComboPoints += Points;
	}
	void Crash(size_t K = 0)
	{
		Input& I = Riders[K];
		++I.Crashes;
		I.Combo = I.ComboPoints = I.LastPoints = 0;
		I.bAir = I.bRush = false;
	}
	size_t Count(Shot From, Shot To) const
	{
		return static_cast<size_t>(std::count_if(All.begin(), All.end(), [&](const Command& C) { return C.Do == Kind::Play && C.What >= From && C.What <= To; }));
	}
	const Command* Last(Shot From, Shot To) const
	{
		for (size_t I = All.size(); I-- > 0;) if (All[I].Do == Kind::Play && All[I].What >= From && All[I].What <= To) return &All[I];
		return nullptr;
	}

	/** The rules that must be true for each list of orders. */
	void Examine() const
	{
		std::array<double, 6> End;
		End.fill(-1);
		double SoloFrom = -1, SoloTo = -1;
		Shot Before = Shot::Count;
		std::vector<double> Starts;
		for (size_t I = 0; I < All.size(); ++I)
		{
			const Command& C = All[I];
			if (C.Do == Kind::StopAll)
			{
				for (double& E : End) E = std::min(E, C.From);
				SoloTo = std::min(SoloTo, C.From);
				continue;
			}
			if (C.Do == Kind::StopRail) { End[static_cast<size_t>(Layer::Rail)] = C.From; CHECK(OnGrid(C.From, 0.5)); continue; }
			if (C.Do == Kind::Duck) { CHECK(C.To > C.From); CHECK(OnGrid(C.To, 1.0)); for (double L : C.Level) CHECK(L >= 0 && L <= 1); continue; }
			const ShotInfo& Data = Info(C.What);
			const size_t Where = static_cast<size_t>(Data.Where);
			const bool bSolo = C.What == Shot::Solo2 || C.What == Shot::Solo4;
			// Each sound starts on its grid, and early enough for the mixer.
			const bool bNow = C.What == Shot::PowerDown;
			if (!bNow) CHECK(C.From >= At[I] + 0.05 * Bpm / 60);
			CHECK(C.From < At[I] + 8);
			CHECK(bNow || OnGrid(C.From, Data.Where == Layer::Hit ? 0.25 : C.What <= Shot::Scratch9 || Data.Where == Layer::Rail ? 0.5 : 1.0));
			CHECK(C.From >= End[Where] - 1e-6); // Not two of one layer.
			CHECK(C.What != Before || Data.Where == Layer::Hit || Data.Where == Layer::Stop || bSolo); // Not the same two times in a row.
			CHECK(C.Gain > 0 && C.Gain <= 1);
			const double To = C.From + Data.Beats - C.Skip;
			if (bSolo)
			{
				CHECK(OnGrid(C.From, 4) && OnGrid(To, 4));
				// The stems stop for exactly this time.
				bool bDuck = false;
				for (const Command& D : All) bDuck |= D.Do == Kind::Duck && std::abs(D.From - C.From) < 1e-9 && std::abs(D.To - To) < 1e-9 && D.Level[Base] == 0;
				CHECK(bDuck);
				SoloFrom = C.From;
				SoloTo = To;
			}
			else if (Data.Where != Layer::Hit && Data.Where != Layer::Stop) CHECK(C.From >= SoloTo - 1e-6 || To <= SoloFrom + 1e-6);
			if (Data.Where == Layer::Drums) CHECK(OnGrid(To, 1));
			if (Data.Where == Layer::Rail) CHECK(OnGrid(To, 4));
			End[Where] = To;
			if (Data.Where != Layer::Rail && Data.Where != Layer::Hit) Before = C.What;
			if (Data.Where != Layer::Stop) Starts.push_back(C.From);
		}
		std::sort(Starts.begin(), Starts.end());
		for (size_t I = 5; I < Starts.size(); ++I) CHECK(Starts[I] - Starts[I - 5] > 2.0); // Never a mess.
	}
};

static bool Same(const std::vector<Command>& A, const std::vector<Command>& B)
{
	if (A.size() != B.size()) return false;
	for (size_t I = 0; I < A.size(); ++I)
		if (A[I].Do != B[I].Do || A[I].What != B[I].What || A[I].From != B[I].From || A[I].To != B[I].To || A[I].Gain != B[I].Gain) return false;
	return true;
}

static void Rules_()
{
	{ // A calm ride: only the groove, and nothing happens.
		Bench B;
		B.Run(64);
		CHECK(B.All.empty());
		CHECK(B.Mind.Now()[Base] > 0.95 && B.Mind.Now()[Melody] > 0.6 && B.Mind.Now()[Energy] < 0.1 && B.Mind.Now()[Full] < 0.01);
	}
	{ // A small trick: a short scratch on the next eighth.
		Bench B;
		B.Run(9.3);
		B.Land(100);
		B.Run(4);
		CHECK(B.All.size() == 1 && B.Count(Shot::Scratch0, Shot::Scratch9) == 1 && std::abs(B.All[0].From - 9.5) < 1e-9);
		B.Examine();
	}
	{ // A big trick: a fill and an answer on the next beat, and both end.
		Bench B;
		B.Run(9.3);
		B.Land(1500);
		B.Run(4);
		CHECK(B.Count(Shot::Fill1A, Shot::Fill4B) == 1 && B.Count(Shot::HornA, Shot::Guitar) == 1);
		CHECK(B.Last(Shot::Fill1A, Shot::Fill4B)->From == 10 && B.Last(Shot::HornA, Shot::Guitar)->From == 10);
		B.Examine();
	}
	{ // The third trick gets a long scratch, the fifth a solo, the eighth a long solo.
		Bench B;
		for (int I = 0; I < 3; ++I) { B.Run(6.3); B.Land(100); }
		B.Run(1);
		CHECK(B.Count(Shot::Long0, Shot::Long2) == 1);
		B.Run(5);
		B.Land(100);
		B.Run(6);
		B.Land(100);
		B.Run(5);
		CHECK(B.Count(Shot::Solo2, Shot::Solo2) == 1);
		B.Run(30);
		for (int I = 0; I < 3; ++I) { B.Run(3); B.Land(100); }
		B.Run(6);
		CHECK(B.Count(Shot::Solo4, Shot::Solo4) == 1);
		CHECK(B.Mind.Now()[Energy] > 0.9 && B.Mind.Now()[Full] > 0.5);
		B.Examine();
		// The combo ends: the record runs back and the calm groove returns.
		B.Run(20);
		B.Riders[0].Combo = B.Riders[0].ComboPoints = 0;
		B.Run(12);
		CHECK(B.Count(Shot::Backspin, Shot::Backspin) == 1 && B.Mind.Now()[Full] < 0.05);
		CHECK(OnGrid(B.Last(Shot::Backspin, Shot::Backspin)->From + 2, 4));
		B.Examine();
	}
	{ // Big air: a thin mix. The landing opens it, with a deep hit, also when there is no trick.
		Bench B;
		B.Riders[0].Combo = 3;
		B.Run(8);
		CHECK(B.Mind.Now()[Energy] > 0.8);
		B.Riders[0].bAir = true;
		B.Run(3.2); // 2 s.
		CHECK(B.Mind.Cutoff() < 900 && B.Mind.Now()[Energy] < 0.5);
		B.Land(0);
		B.Run(1);
		CHECK(B.Mind.Cutoff() > 15000 && B.Mind.Now()[Energy] > 0.9);
		CHECK(B.Count(Shot::Impact, Shot::Impact) == 1 && B.All.size() == 1);
		B.Examine();
	}
	{ // A small hop changes nothing. Air that never ends (a new run in the air) does not stay thin.
		Bench B;
		B.Run(4);
		B.Riders[0].bAir = true;
		B.Run(0.5);
		B.Land(0);
		B.Run(4);
		CHECK(B.All.empty() && B.Mind.Cutoff() > 19000);
		B.Riders[0].bAir = true;
		B.Run(4);
		B.Riders[0] = Input();
		B.Run(2);
		CHECK(B.Mind.Cutoff() > 19000);
	}
	{ // A rail: a sound until the rail ends, in time with the bar.
		Bench B;
		B.Run(5.2);
		B.Riders[0].bRail = true;
		B.Run(9);
		CHECK(B.Count(Shot::Rail0, Shot::Rail1) >= 2);
		B.Riders[0].bRail = false;
		B.Run(6);
		CHECK(B.All.back().Do == Kind::StopRail);
		const size_t Before = B.All.size();
		B.Run(8);
		CHECK(B.All.size() == Before);
		B.Examine();
	}
	{ // Rush: all stems. A crash: silence at once, and the music is back on a bar.
		Bench B;
		B.Riders[0].Combo = 2;
		B.Run(3);
		B.Riders[0].bRush = true;
		B.Run(4);
		for (double L : B.Mind.Now()) CHECK(L > 0.95);
		B.Run(2.7);
		B.Crash();
		const double Fall = B.Beat;
		B.Tick();
		const auto Stop = std::find_if(B.All.begin(), B.All.end(), [](const Command& C) { return C.Do == Kind::StopAll; });
		CHECK(Stop != B.All.end() && Stop->From <= Fall + 0.1);
		CHECK(B.Last(Shot::PowerDown, Shot::PowerDown) != nullptr);
		const Command& Quiet = B.All.back();
		CHECK(Quiet.Do == Kind::Duck && OnGrid(Quiet.To, 4) && Quiet.To > Fall + 1.9 && Quiet.To < Fall + 6.2 && Quiet.Level[Base] == 0);
		// Two crashes, one after the other.
		B.Run(1);
		B.Crash();
		B.Run(12);
		CHECK(B.Mind.Now()[Full] < 0.05);
		B.Examine();
	}
	{ // A crash in a solo stops it.
		Bench B;
		B.Riders[0].Combo = 4;
		B.Run(5);
		B.Land(100);
		B.Run(6);
		CHECK(B.Count(Shot::Solo2, Shot::Solo2) == 1);
		B.Crash();
		B.Run(6);
		B.Land(100);
		B.Run(2);
		CHECK(B.Count(Shot::Scratch0, Shot::Scratch9) >= 1);
		B.Examine();
	}
	{ // The finish: one last chord, then a calm groove. A new run starts again.
		Bench B;
		B.Run(5);
		B.Riders[0].bFinished = true;
		B.Run(12);
		CHECK(B.Count(Shot::Finish, Shot::Finish) == 1 && B.Mind.Now()[Energy] < 0.05);
		B.Riders[0] = Input();
		B.Run(2);
		B.Land(100);
		B.Run(2);
		CHECK(B.Count(Shot::Scratch0, Shot::Scratch9) == 1);
	}
	{ // Two riders: the best combo leads, and a crash of the other one does not stop the music.
		Bench B(1, 90, 2);
		B.Riders[1].Combo = 4;
		B.Run(8);
		CHECK(B.Mind.Now()[Energy] > 0.9);
		B.Crash(0);
		B.Run(4);
		CHECK(B.Count(Shot::PowerDown, Shot::PowerDown) == 0);
		B.Riders[0].bFinished = true;
		B.Run(4);
		CHECK(B.Count(Shot::Finish, Shot::Finish) == 0);
		B.Crash(1);
		B.Run(4);
		CHECK(B.Count(Shot::PowerDown, Shot::PowerDown) == 1);
	}
	{ // No riders, and a slow game.
		Bench B;
		B.Riders.clear();
		B.Run(4);
		B.Riders.resize(1);
		B.Fps = 7;
		B.Run(8);
		CHECK(B.All.empty());
	}
}

/** Random play for a long time. The rules must hold, and the same seed must give the same music. */
static void Chaos()
{
	size_t Orders = 0;
	for (std::uint32_t Seed = 1; Seed <= 60; ++Seed)
	{
		const auto Make = [Seed](std::uint32_t MusicSeed)
		{
			Bench B(MusicSeed, Tracks[Seed % Tracks.size()].Bpm);
			B.Fps = 25 + Seed * 2;
			std::uint32_t State = Seed * 7919;
			const auto Dice = [&State](std::uint32_t Sides) { State = State * 1664525u + 1013904223u; return (State >> 12) % Sides; };
			for (int I = 0; I < 220; ++I)
			{
				Input& R = B.Riders[0];
				switch (Dice(9))
				{
				case 0: case 1: R.bRail = false; R.bAir = true; break;
				case 2: case 3: R.bRail = false; B.Land(static_cast<int>(50 + Dice(1800))); break;
				case 4: R.bAir = false; R.bRail = Dice(2) == 0; break;
				case 5: if (Dice(4) == 0) B.Crash(); break;
				case 6: R.Boost = Dice(100) / 100.0; R.bRush = Dice(3) == 0; break;
				case 7: if (Dice(3) == 0) R.Combo = R.ComboPoints = 0; break;
				default: if (Dice(12) == 0) R = Input(); break;
				}
				B.Run(0.1 + Dice(50) / 10.0);
			}
			B.Examine();
			return B.All;
		};
		const std::vector<Command> First = Make(Seed);
		Orders += First.size();
		if (Seed % 6 == 0)
		{
			CHECK(Same(First, Make(Seed)));
			CHECK(!Same(First, Make(Seed + 1000)));
		}
	}
	std::printf("chaos: %zu orders\n", Orders);
}

/** Real rides on all courses. */
static void Rides()
{
	std::array<int, static_cast<size_t>(ShotCount)> Heard{};
	for (int Course = 0; Course < static_cast<int>(RiderSim::Slope::All().size()); ++Course)
		for (int Strand = 0; Strand < 3; ++Strand)
		{
			RiderSim::Slope::Select(Course);
			RiderSim::Rider Rider;
			Bench B(static_cast<std::uint32_t>(Course * 3 + Strand), Tracks[static_cast<size_t>(TrackOfCourse(Course))].Bpm);
			for (int I = 0; I < 60 * 100 && !(Rider.bFinished && B.Last(Shot::Finish, Shot::Finish)); ++I)
			{
				for (int K = 0; K < 2; ++K) Rider.Step(MusicRide::Play(Rider, Strand, Strand * 24 + 1), 1 / 120.0);
				B.Riders[0] = Read(Rider);
				B.Tick();
			}
			B.Examine();
			CHECK(B.Count(Shot::Finish, Shot::Finish) == 1);
			CHECK(Course == 0 || B.Count(Shot::Scratch0, Shot::Guitar) >= 5);
			for (const Command& C : B.All) if (C.Do == Kind::Play) ++Heard[static_cast<size_t>(C.What)];
		}
	std::printf("rides:");
	int Kinds = 0;
	for (int I = 0; I < ShotCount; ++I)
	{
		Kinds += Heard[static_cast<size_t>(I)] > 0;
		std::printf(" %s %d", Info(static_cast<Shot>(I)).Name, Heard[static_cast<size_t>(I)]);
	}
	std::printf("\n");
	CHECK(Kinds > ShotCount * 3 / 4);
}

/** The sound engine with test tones. */
static void Sound()
{
	const auto B = std::make_unique<Bank>();
	B->Bpm = 100;
	const std::int64_t Beat = std::llround(B->BeatFrames());
	for (size_t S = 0; S < B->Stems.size(); ++S) B->Stems[S].Data.assign(static_cast<size_t>(Beat * 8 * 2), static_cast<std::int16_t>(1000 << S));
	for (Clip& C : B->Shots) C.Data.assign(static_cast<size_t>(Beat * 2), 4000);
	CHECK(B->IsGood());
	const auto Render = [&](const std::vector<Command>& Orders, double Beats, const Levels& Strength, int Step, double Volume = 1.0)
	{
		Mixer M(*B);
		M.Volume = Volume;
		M.SetLevels(Strength, 20000);
		std::vector<std::int16_t> Out(static_cast<size_t>(2 * std::llround(Beats * static_cast<double>(Beat))));
		for (const Command& C : Orders) M.Do(C);
		for (size_t At = 0; At < Out.size();)
		{
			const int Now = static_cast<int>(std::min(static_cast<size_t>(Step), (Out.size() - At) / 2));
			M.Render(&Out[At], Now);
			At += static_cast<size_t>(2 * Now);
		}
		return Out;
	};
	const size_t Delay = 64; // The limiter needs one block.
	const auto Left = [&](const std::vector<std::int16_t>& Out, double At) { return static_cast<double>(Out[2 * (static_cast<size_t>(std::llround(At * static_cast<double>(Beat))) + Delay)]); };
	Command Hit;
	Hit.What = Shot::Thump;
	Hit.From = 2;
	Command Hole;
	Hole.Do = Kind::Duck;
	Hole.From = 4;
	Hole.To = 6;
	Hole.Level = {0, 0, 0, 0};
	const auto Out = Render({Hit, Hole}, 10, {1, 0, 0, 0}, 777);
	CHECK(std::abs(Left(Out, 1.5) - 1000) < 3);
	// The sound starts on exactly the right sample, and ends there.
	const size_t Start = 2 * (static_cast<size_t>(2 * Beat) + Delay);
	CHECK(Out[Start - 2] < 1010 && Out[Start] > 4900);
	CHECK(std::abs(Left(Out, 2.99) - 5000) < 5 && std::abs(Left(Out, 3.0) - 1000) < 5);
	// Silence from the start of the duck to its end, with edges of 4 ms inside.
	CHECK(std::abs(Left(Out, 3.999) - 1000) < 5 && Left(Out, 4.02) < 2 && Left(Out, 5.98) < 2 && std::abs(Left(Out, 6.0) - 1000) < 5);
	CHECK(std::abs(Left(Out, 9) - 1000) < 5); // Past the end of the loop.
	// The size of the game's audio blocks changes nothing.
	CHECK(Out == Render({Hit, Hole}, 10, {1, 0, 0, 0}, 64) && Out == Render({Hit, Hole}, 10, {1, 0, 0, 0}, 1024));
	// Too loud: the limiter holds it.
	std::vector<Command> Many;
	for (int I = 0; I < 12; ++I) { Hit.From = 1 + I * 0.25; Many.push_back(Hit); }
	for (std::int16_t X : Render(Many, 6, {1, 1, 1, 1}, 512, 1.5)) CHECK(X <= 27900);
	// The stop order ends all, also a sound that did not start.
	Command End;
	End.Do = Kind::StopAll;
	End.From = 2;
	Hit.From = 3;
	CHECK(std::abs(Left(Render({Hit, End}, 5, {1, 0, 0, 0}, 512), 3.5) - 1000) < 5);

	// A small WAV file.
	std::vector<std::uint8_t> Wav;
	const auto Put = [&Wav](const char* Text) { for (int I = 0; I < 4; ++I) Wav.push_back(static_cast<std::uint8_t>(Text[I])); };
	const auto Add = [&Wav](std::uint32_t Value, int Count) { for (int I = 0; I < Count; ++I) Wav.push_back(static_cast<std::uint8_t>(Value >> (8 * I))); };
	Put("RIFF"); Add(56, 4); Put("WAVE"); Put("junk"); Add(3, 4); Add(0, 4);
	Put("fmt "); Add(16, 4); Add(1, 2); Add(2, 2); Add(48000, 4); Add(192000, 4); Add(4, 2); Add(16, 2);
	Put("data"); Add(8, 4); Add(100, 2); Add(0xFFFF, 2); Add(7, 2); Add(0x8000, 2);
	Clip C;
	CHECK(ReadWav(Wav.data(), Wav.size(), C) && C.Frames() == 2 && C.Data[0] == 100 && C.Data[1] == -1 && C.Data[3] == -32768);
	for (size_t Size = 0; Size < Wav.size() - 8; ++Size) CHECK(!ReadWav(Wav.data(), Size, C)); // A broken file is not a crash.
}

/** The lengths in MusicMix.h must fit the files that Art/make_music.py made. */
static void Files()
{
	std::ifstream File("../Art/music/manifest.json");
	const std::string Text((std::istreambuf_iterator<char>(File)), std::istreambuf_iterator<char>());
	CHECK(!Text.empty());
	if (Text.empty()) return;
	const auto Number = [&Text](size_t From, const std::string& Key)
	{
		const size_t At = Text.find("\"" + Key + "\":", From);
		return At == std::string::npos ? -1.0 : std::strtod(Text.c_str() + At + Key.size() + 3, nullptr);
	};
	for (const Track& T : Tracks)
	{
		const size_t At = Text.find("\"name\": \"" + std::string(T.Name) + "\"");
		CHECK(At != std::string::npos);
		if (At == std::string::npos) continue;
		const double Beat = 60.0 * Rate / T.Bpm;
		CHECK(Number(At, "bpm") == T.Bpm && Number(At, "bars") == T.Bars);
		CHECK(Number(At, "samples") == std::llround(Beat * 4 * T.Bars));
		for (int I = 0; I < StemCount; ++I)
		{
			const size_t Where = Text.find("\"file\": \"" + std::string(T.Name) + "/" + StemName(I) + ".ogg\"");
			CHECK(Where != std::string::npos && Number(Where, "samples") == std::llround(Beat * 4 * T.Bars));
		}
		for (int I = 0; I < ShotCount; ++I)
		{
			const ShotInfo& Data = Info(static_cast<Shot>(I));
			const size_t Where = Text.find("\"file\": \"" + std::string(T.Name) + "/" + Data.Name + ".ogg\"");
			CHECK(Where != std::string::npos);
			if (Where == std::string::npos) { std::printf("  %s has no %s\n", T.Name, Data.Name); continue; }
			CHECK(Number(Where, "beats") == Data.Beats);
			if (Data.Where == Layer::Rail) CHECK(Number(Where, "samples") == std::llround(Beat * 4));
		}
	}
}

int main()
{
	Rules_();
	Chaos();
	Rides();
	Sound();
	Files();
	std::printf(Failures ? "%d music checks FAILED\n" : "All music checks passed\n", Failures);
	return Failures ? 1 : 0;
}
