// The blast's pressure wave worked out a second time in doubles, beside WARP_SHADER_BODY in
// postshader.cpp, for the pixel tests of the devices that draw it.
#pragma once

#include "postprocess.h"

#include <algorithm>
#include <cmath>
#include <vector>

// Sample(u, v, channel) reads the picture bilinearly with its edges clamped, in the picture's own units.
template <typename Sample>
double Blast_Wave_Reference(const std::vector<DX11PostWarp> & waves, double aspect, double u, double v,
	unsigned channel, const Sample & sample)
{
	const double GLOW_TINT[] = {.4, .38, .34, 0};
	double shiftX = 0, shiftY = 0, dust = 0, light = 1, glow = 0;
	for (const DX11PostWarp & wave : waves) {
		const double squash = std::max(double(wave.RingSquash), .05);
		const double x = (u - wave.CentreX) * aspect;
		const double y = (v - wave.CentreY) / squash;
		double behind = (wave.RingRadius - std::hypot(x, y)) / std::max(double(wave.RingWidth), .0001);
		double inside = (wave.ShockRadius - std::hypot(x, y)) / std::max(wave.Radius * .02, .0015);

		const double seed = wave.Seed, turn = std::atan2(y, x + .000001);
		const double rough = .5 * std::sin(turn * 3 + seed) + .3 * std::sin(turn * 7 + seed * 2.3)
			+ .2 * std::sin(turn * 13 + seed * 4.1);
		const double length = std::max(std::hypot(x, y / squash), .0001);
		if (wave.ShockStrength > 0 && inside >= -4 && inside <= 14) {
			inside += 1.2 * rough;
			const double edge = std::exp(-inside * inside * (inside < 0 ? 4 : 1));
			const double bright = wave.ShockStrength * (.65 + .35 * std::sin(turn * 2 + seed * 1.7));
			glow += bright * (edge + .2 * std::exp(-.35 * std::abs(inside)) * (inside < 0 ? edge : 1));
			const double push = bright * std::min(wave.Radius * .03, .006) * edge;
			shiftX -= x / length * push;
			shiftY -= y / squash / length * push;
		}
		if (wave.RingStrength <= 0 || behind < -3 || behind > 9) continue;

		const double spotX = x * 7 / std::max(double(wave.Radius), .0001);
		const double spotY = y * 7 / std::max(double(wave.Radius), .0001);
		const double clump = std::sin(spotX + 1.7 * std::sin(spotY * .8 + seed))
			* std::sin(spotY + 1.7 * std::sin(spotX * .9 - seed));
		const double grain = std::sin(spotX * 3.1 + 1.5 * std::sin(spotY * 2.3 - seed))
			* std::sin(spotY * 2.9 + 1.5 * std::sin(spotX * 2.6 + seed));
		behind += .5 * rough + .35 * clump + .25 * grain;

		const double patchy = std::clamp(.5 + .4 * clump + .3 * grain, 0., 1.);
		const double crest = std::exp(-behind * behind * (behind < 0 ? 9 : 1.5));
		const double push = wave.RingStrength * std::min(wave.Radius * .08, .016) * crest * (.55 + .45 * patchy);
		shiftX -= x / length * push;
		shiftY -= y / squash / length * push;
		dust +=1.4 * wave.RingStrength * std::max(behind, 0.) * std::exp(1 - behind) * patchy;
		light += .24 * wave.RingStrength
			* (std::exp(-12 * behind * behind) - .7 * std::exp(-4 * (behind - .8) * (behind - .8)));
	}

	const double settle = std::clamp(std::min(u, 1 - u) / .08, 0., 1.) * std::clamp(std::min(v, 1 - v) / .08, 0., 1.);
	const double fromU = u + shiftX / aspect * settle, fromV = v + shiftY * settle;
	const double reach = .0035;
	const double lifted = sample(fromU - reach / aspect, fromV - reach * .4, channel)
		+ sample(fromU + reach * .4 / aspect, fromV - reach, channel)
		+ sample(fromU + reach / aspect, fromV + reach * .4, channel)
		+ sample(fromU - reach * .4 / aspect, fromV + reach, channel);
	const double cover = std::min(dust, .6);
	return (sample(fromU, fromV, channel) * (1 - cover) + lifted * .355 * cover) * light + glow * GLOW_TINT[channel];
}
