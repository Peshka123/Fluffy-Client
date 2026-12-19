/* Copyright © 2026 BestProject Team */
#include "inputs.h"

#include <base/math.h>
#include <engine/shared/config.h>

#include <algorithm>
#include <cmath>

bool BcInputs::BoundedMode()
{
	return ProfileMode();
}

bool BcInputs::PositionPreviewMode()
{
	return g_Config.m_FcInputAdPreview && g_Config.m_BcInputs == BC_INPUTS_RESPONSIVE;
}

bool BcInputs::CustomMotionMode() { return false; }
bool BcInputs::NativeBestMode() { return false; }

bool BcInputs::ProfileMode()
{
	return g_Config.m_BcInputs == BC_INPUTS_RESPONSIVE || g_Config.m_BcInputs == BC_INPUTS_CALIGO;
}

int BcInputs::ProfileInterpolation()
{
	if(g_Config.m_BcInputs == BC_INPUTS_CALIGO)
		return g_Config.m_BcCaligoInterpolation;
	const int Curve = g_Config.m_BcResponsiveInterpolation;
	return std::clamp(Curve < 1 ? g_Config.m_BcBestInputInterpolation : Curve, 1, 3);
}

float BcInputs::ProfileInterpolationAmount(float Fraction, float Distance, int Mode)
{
	return InterpolationAmount(Fraction, Distance, Mode);
}

int BcInputs::CorrectionDurationMs()
{
	return g_Config.m_BcInputs == BC_INPUTS_RESPONSIVE ? std::max(18, g_Config.m_BcResponsiveCorrection) : 0;
}

float BcInputs::EffectiveOffsetTicks()
{
	if(g_Config.m_BcInputs == BC_INPUTS_CALIGO)
		return ProfileOffsetTicks(g_Config.m_BcCaligoAmount, g_Config.m_BcCaligoLatency, g_Config.m_BcCaligoSmoothing, 3.f);
	if(g_Config.m_BcInputs != BC_INPUTS_RESPONSIVE)
		return 0.f;
	const int Smoothing = g_Config.m_BcResponsiveSmoothing;
	return ProfileOffsetTicks(g_Config.m_BcResponsiveAmount, g_Config.m_BcResponsiveLatency,
		Smoothing < 0 ? g_Config.m_BcBestInputSmoothing : Smoothing, 3.f);
}

int BcInputs::PredictionTicks(float OffsetTicks)
{
	if(OffsetTicks <= 0.0f)
		return 0;
	return (int)std::ceil(OffsetTicks);
}

int BcInputs::PredictionTicksOthers(float OffsetTicks)
{
	return PredictionTicks(OffsetTicks);
}

void BcInputs::ApplyOffset(float OffsetTicks, int &Tick, float &Intra)
{
	if(OffsetTicks <= 0.0f)
		return;

	const int WholeTicks = (int)OffsetTicks;
	const float OffsetIntra = OffsetTicks - WholeTicks;

	const float CombinedIntra = Intra + OffsetIntra;
	const int CarryOverTicks = (int)CombinedIntra;

	Tick += WholeTicks + CarryOverTicks;
	Intra = CombinedIntra - CarryOverTicks;
}

float BcInputs::BestInterpolationAmount(float Fraction, float DeltaLength, bool Enable)
{
	if(!Enable)
		return Fraction;

	return InterpolationAmount(Fraction, DeltaLength, ProfileMode() ? ProfileInterpolation() : g_Config.m_BcBestInputInterpolation);
}

vec2 BcInputs::BestInterpolate(vec2 PrevPos, vec2 CurPos, float Fraction, bool Enable)
{
	return mix(PrevPos, CurPos, BestInterpolationAmount(Fraction, length(CurPos - PrevPos), Enable));
}

float BcInputs::BestInterpolate(float PrevPos, float CurPos, float Fraction, bool Enable)
{
	return mix(PrevPos, CurPos, BestInterpolationAmount(Fraction, absolute(CurPos - PrevPos), Enable));
}

bool BcInputs::AnyOthers()
{
	return g_Config.m_BcInputs == BC_INPUTS_CALIGO ? g_Config.m_BcCaligoOthers != 0 :
		g_Config.m_BcInputs == BC_INPUTS_RESPONSIVE && g_Config.m_BcBestInputOthers != 0;
}

bool BcInputs::ImmediateOthers()
{
	return AnyOthers();
}
