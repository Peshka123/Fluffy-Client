/* Copyright © 2026 BestProject Team */
#ifndef GAME_CLIENT_COMPONENTS_BESTCLIENT_INPUTS_H
#define GAME_CLIENT_COMPONENTS_BESTCLIENT_INPUTS_H

#include <base/vmath.h>
#include "bounded_input.h"

namespace BcInputs
{
	bool BoundedMode();
	bool PositionPreviewMode();
	bool NativeBestMode();
	bool CustomMotionMode();
	bool ProfileMode();
	int ProfileInterpolation();
	float ProfileInterpolationAmount(float Fraction, float Distance, int Mode);
	int CorrectionDurationMs();
	float EffectiveOffsetTicks();

	int PredictionTicks(float OffsetTicks);
	int PredictionTicksOthers(float OffsetTicks);

	void ApplyOffset(float OffsetTicks, int &Tick, float &Intra);

	float BestInterpolationAmount(float Fraction, float DeltaLength, bool Enable);
	vec2 BestInterpolate(vec2 PrevPos, vec2 CurPos, float Fraction, bool Enable);
	float BestInterpolate(float PrevPos, float CurPos, float Fraction, bool Enable);

	bool AnyOthers();
	bool ImmediateOthers();
} // namespace BcInputs

#endif
