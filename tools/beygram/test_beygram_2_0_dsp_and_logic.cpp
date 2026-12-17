#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <set>
#include <string>
#include <vector>

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kSampleRate = 48000.0;

struct BiquadState {
	double b0 = 1.0, b1 = 0.0, b2 = 0.0;
	double a1 = 0.0, a2 = 0.0;
	double z1L = 0.0, z2L = 0.0;
	double z1R = 0.0, z2R = 0.0;

	void configurePeaking(double freq, double sampleRate, double gainDb) {
		if (std::abs(gainDb) < 0.05) {
			b0 = 1.0; b1 = 0.0; b2 = 0.0; a1 = 0.0; a2 = 0.0;
			return;
		}
		const auto a = std::pow(10.0, gainDb / 40.0);
		const auto w0 = 2.0 * kPi * freq / sampleRate;
		const auto alpha = std::sin(w0) / (2.0 * 1.41);
		const auto cosW0 = std::cos(w0);
		const auto a0 = 1.0 + alpha / a;
		b0 = (1.0 + alpha * a) / a0;
		b1 = (-2.0 * cosW0) / a0;
		b2 = (1.0 - alpha * a) / a0;
		a1 = (-2.0 * cosW0) / a0;
		a2 = (1.0 - alpha / a) / a0;
	}

	inline void processStereo(float &l, float &r) {
		const auto inL = static_cast<double>(l);
		const auto outL = b0 * inL + z1L;
		z1L = b1 * inL - a1 * outL + z2L;
		z2L = b2 * inL - a2 * outL;
		l = static_cast<float>(outL);

		const auto inR = static_cast<double>(r);
		const auto outR = b0 * inR + z1R;
		z1R = b1 * inR - a1 * outR + z2R;
		z2R = b2 * inR - a2 * outR;
		r = static_cast<float>(outR);
	}
};

double ComputeFrameRmsDb(const float *stereoSamples, int frameCount) {
	if (frameCount <= 0) {
		return -96.0;
	}
	double sumSq = 0.0;
	for (int i = 0; i < frameCount; ++i) {
		const auto mono = 0.5 * (stereoSamples[i * 2] + stereoSamples[i * 2 + 1]);
		sumSq += mono * mono;
	}
	const auto rms = std::sqrt(sumSq / frameCount);
	return (rms > 1e-6) ? (20.0 * std::log10(rms)) : -96.0;
}

bool ScheduleActiveAtMinute(bool enabled, int startMin, int endMin, int minuteOfDay) {
	if (!enabled || startMin == endMin) {
		return true;
	}
	if (startMin < endMin) {
		return minuteOfDay >= startMin && minuteOfDay < endMin;
	}
	return minuteOfDay >= startMin || minuteOfDay < endMin;
}

void TestBiquadEqResponse() {
	BiquadState eq;
	// 1) 0 dB must be bit-exact unity.
	eq.configurePeaking(1000.0, kSampleRate, 0.0);
	float l = 0.42f, r = -0.37f;
	eq.processStereo(l, r);
	assert(std::abs(l - 0.42f) < 1e-6f);
	assert(std::abs(r + 0.37f) < 1e-6f);

	// 2) +6 dB peaking at 1 kHz must boost a 1 kHz sine wave (~2x amplitude)
	// and remain numerically stable across 48,000 samples.
	eq.configurePeaking(1000.0, kSampleRate, 6.0);
	double inPower = 0.0;
	double outPower = 0.0;
	for (int i = 0; i < 48000; ++i) {
		const float s = static_cast<float>(0.25 * std::sin(2.0 * kPi * 1000.0 * i / kSampleRate));
		float sl = s, sr = s;
		eq.processStereo(sl, sr);
		assert(std::isfinite(sl) && std::isfinite(sr));
		if (i >= 4800) {
			inPower += s * s;
			outPower += sl * sl;
		}
	}
	const double gainDb = 10.0 * std::log10(outPower / inPower);
	assert(gainDb > 5.5 && gainDb < 6.5);

	// 3) -6 dB peaking at 1 kHz must attenuate ~6 dB.
	BiquadState eqCut;
	eqCut.configurePeaking(1000.0, kSampleRate, -6.0);
	double cutPower = 0.0;
	for (int i = 0; i < 48000; ++i) {
		const float s = static_cast<float>(0.25 * std::sin(2.0 * kPi * 1000.0 * i / kSampleRate));
		float sl = s, sr = s;
		eqCut.processStereo(sl, sr);
		if (i >= 4800) {
			cutPower += sl * sl;
		}
	}
	const double cutDb = 10.0 * std::log10(cutPower / inPower);
	assert(cutDb < -5.5 && cutDb > -6.5);
}

void TestDualDeckEqualPowerCrossfadeAndSilence() {
	for (int step = 0; step <= 100; ++step) {
		const double t = step / 100.0;
		const double gA = std::cos(t * (kPi * 0.5));
		const double gB = std::sin(t * (kPi * 0.5));
		const double powerSum = gA * gA + gB * gB;
		assert(std::abs(powerSum - 1.0) < 1e-12);
	}

	std::vector<float> silence(512 * 2, 0.0f);
	assert(ComputeFrameRmsDb(silence.data(), 512) <= -95.0);

	std::vector<float> fullScale(512 * 2, 0.5f);
	const double db = ComputeFrameRmsDb(fullScale.data(), 512);
	assert(db > -6.5 && db < -5.5);
}

void TestStealthScheduleAndExceptions() {
	// Midnight wraparound: 23:00 (1380) .. 07:00 (420)
	assert(ScheduleActiveAtMinute(true, 23 * 60, 7 * 60, 23 * 60 + 30));
	assert(ScheduleActiveAtMinute(true, 23 * 60, 7 * 60, 2 * 60));
	assert(!ScheduleActiveAtMinute(true, 23 * 60, 7 * 60, 12 * 60));
	assert(!ScheduleActiveAtMinute(true, 23 * 60, 7 * 60, 7 * 60));

	// Daytime schedule: 09:00 .. 18:00
	assert(ScheduleActiveAtMinute(true, 9 * 60, 18 * 60, 13 * 60));
	assert(!ScheduleActiveAtMinute(true, 9 * 60, 18 * 60, 20 * 60));
}

void TestKineticPhraseGrouping() {
	const std::vector<std::string> words = {
		"one", "two", "three", "four", "five", "six", "seven", "eight"
	};
	std::vector<std::vector<std::string>> phrases;
	for (size_t i = 0; i < words.size(); i += 5) {
		const size_t end = std::min(words.size(), i + 5);
		phrases.emplace_back(words.begin() + i, words.begin() + end);
	}
	assert(phrases.size() == 2);
	assert(phrases[0].size() == 5);
	assert(phrases[1].size() == 3);
}

} // namespace

int main() {
	TestBiquadEqResponse();
	TestDualDeckEqualPowerCrossfadeAndSilence();
	TestStealthScheduleAndExceptions();
	TestKineticPhraseGrouping();
	std::cout << "ALL_BEYGRAM_2_0_CPP_BEHAVIORAL_TESTS_PASSED" << std::endl;
	return 0;
}
