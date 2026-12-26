// Rides a course and writes the music of that ride. Tools/music_demo.py compiles and starts it.
// Arguments: folder with WAV files, track, course, strand, style of the rider, seed, output (raw, 16 bit, stereo, 48 kHz).

#include "../Source/SnowboardSupercross/MusicMixer.h"
#include "MusicRide.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <memory>

static bool Load(const std::string& Path, MusicMix::Clip& Out)
{
	std::ifstream File(Path, std::ios::binary);
	const std::vector<char> Bytes((std::istreambuf_iterator<char>(File)), std::istreambuf_iterator<char>());
	const bool bGood = MusicMix::ReadWav(reinterpret_cast<const std::uint8_t*>(Bytes.data()), Bytes.size(), Out);
	if (!bGood) std::printf("cannot read %s\n", Path.c_str());
	return bGood;
}

int main(int Count, char** Words)
{
	if (Count < 8) return 1;
	const std::string Folder = std::string(Words[1]) + "/";
	const MusicMix::Track& Song = MusicMix::Tracks[static_cast<size_t>(std::atoi(Words[2]))];
	const auto Sounds = std::make_unique<MusicMix::Bank>();
	Sounds->Bpm = Song.Bpm;
	for (int I = 0; I < MusicMix::StemCount; ++I)
		if (!Load(Folder + MusicMix::StemName(I) + ".wav", Sounds->Stems[static_cast<size_t>(I)])) return 1;
	for (int I = 0; I < MusicMix::ShotCount; ++I)
		if (!Load(Folder + MusicMix::Info(static_cast<MusicMix::Shot>(I)).Name + ".wav", Sounds->Shots[static_cast<size_t>(I)])) return 1;
	if (!Sounds->IsGood()) { std::printf("the stems do not fit together\n"); return 1; }

	RiderSim::Slope::Select(std::atoi(Words[3]));
	RiderSim::Rider Rider;
	MusicMix::Mixer Mixer(*Sounds);
	MusicMix::Director Director(static_cast<std::uint32_t>(std::atoi(Words[6])));
	std::ofstream Out(Words[7], std::ios::binary);
	std::vector<std::int16_t> Sound(2 * MusicMix::Rate / 60);
	std::vector<MusicMix::Command> Orders;
	double After = 0;
	int Tricks = 0, Falls = 0;
	for (int Frame = 0; After < 9.0 && Frame < 60 * 150; ++Frame)
	{
		const double Seconds = Frame / 60.0;
		if (Seconds > 5.0 && !Rider.bFinished) // The music starts a little before the run.
			for (int I = 0; I < 2; ++I) Rider.Step(MusicRide::Play(Rider, std::atoi(Words[4]), std::atoi(Words[5])), 1 / 120.0);
		if (Rider.bFinished) After += 1 / 60.0;
		if (Rider.TrickCount > Tricks) std::printf("%6.2f s         trick %-34s %5d points, combo %d\n", Seconds, Rider.LastTrick.c_str(), Rider.LastPoints, Rider.Combo);
		if (Rider.Crashes > Falls) std::printf("%6.2f s         crash\n", Seconds);
		Tricks = Rider.TrickCount;
		Falls = Rider.Crashes;
		Orders.clear();
		Director.Update(Mixer.Beat(), Song.Bpm, {MusicMix::Read(Rider)}, Orders);
		for (const MusicMix::Command& C : Orders)
		{
			Mixer.Do(C);
			if (C.Do == MusicMix::Command::Kind::Play)
				std::printf("%6.2f s   beat %6.2f  %s\n", C.From * 60 / Song.Bpm, C.From, MusicMix::Info(C.What).Name);
		}
		Mixer.SetLevels(Director.Now(), Director.Cutoff());
		Mixer.Render(Sound.data(), MusicMix::Rate / 60);
		Out.write(reinterpret_cast<const char*>(Sound.data()), static_cast<std::streamsize>(Sound.size() * 2));
	}
	return 0;
}
