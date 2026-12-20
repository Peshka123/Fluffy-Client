/* (c) Magnus Auvinen. See licence.txt in the root of the distribution for more information. */
/* If you are missing that file, acquire a complete release at teeworlds.com.                */
#include "ui_rect.h"

#include <engine/graphics.h>

struct CFluffyPartition { CUIRect m_First, m_Second; };
static_assert(sizeof(CUIRect) == 4 * sizeof(float));
extern "C" CFluffyPartition fluffy_partition(CUIRect, float, int, int);
extern "C" CUIRect fluffy_margin(CUIRect, float, float);
extern "C" int fluffy_inside(CUIRect, float, float);

IGraphics *CUIRect::ms_pGraphics = nullptr;

static void SplitRect(CUIRect Rect, float Cut, bool Vertical, int Side, CUIRect *pFirst, CUIRect *pSecond)
{
	const auto Result = fluffy_partition(Rect, Cut, Vertical, Side);
	if(pFirst)
		*pFirst = Result.m_First;
	if(pSecond)
		*pSecond = Result.m_Second;
}

void CUIRect::HSplitMid(CUIRect *pTop, CUIRect *pBottom, float Spacing) const
{
	SplitRect(*this, Spacing, false, 0, pTop, pBottom);
}

void CUIRect::HSplitTop(float Cut, CUIRect *pTop, CUIRect *pBottom) const
{
	SplitRect(*this, Cut, false, -1, pTop, pBottom);
}

void CUIRect::HSplitBottom(float Cut, CUIRect *pTop, CUIRect *pBottom) const
{
	SplitRect(*this, Cut, false, 1, pTop, pBottom);
}

void CUIRect::VSplitMid(CUIRect *pLeft, CUIRect *pRight, float Spacing) const
{
	SplitRect(*this, Spacing, true, 0, pLeft, pRight);
}

void CUIRect::VSplitLeft(float Cut, CUIRect *pLeft, CUIRect *pRight) const
{
	SplitRect(*this, Cut, true, -1, pLeft, pRight);
}

void CUIRect::VSplitRight(float Cut, CUIRect *pLeft, CUIRect *pRight) const
{
	SplitRect(*this, Cut, true, 1, pLeft, pRight);
}

void CUIRect::Margin(vec2 Cut, CUIRect *pOtherRect) const
{
	*pOtherRect = fluffy_margin(*this, Cut.x, Cut.y);
}

void CUIRect::Margin(float Cut, CUIRect *pOtherRect) const
{
	Margin(vec2(Cut, Cut), pOtherRect);
}

void CUIRect::VMargin(float Cut, CUIRect *pOtherRect) const
{
	Margin(vec2(Cut, 0.0f), pOtherRect);
}

void CUIRect::HMargin(float Cut, CUIRect *pOtherRect) const
{
	Margin(vec2(0.0f, Cut), pOtherRect);
}

bool CUIRect::Inside(vec2 Point) const
{
	return fluffy_inside(*this, Point.x, Point.y) != 0;
}

void CUIRect::Draw(ColorRGBA Color, int Corners, float Rounding) const
{
	ms_pGraphics->DrawRect(x, y, w, h, Color, Corners, Rounding);
}

void CUIRect::Draw4(ColorRGBA ColorTopLeft, ColorRGBA ColorTopRight, ColorRGBA ColorBottomLeft, ColorRGBA ColorBottomRight, int Corners, float Rounding) const
{
	ms_pGraphics->DrawRect4(x, y, w, h, ColorTopLeft, ColorTopRight, ColorBottomLeft, ColorBottomRight, Corners, Rounding);
}

void CUIRect::DrawOutline(ColorRGBA Color) const
{
	const IGraphics::CLineItem aArray[] = {
		IGraphics::CLineItem(x, y, x + w, y),
		IGraphics::CLineItem(x + w, y, x + w, y + h),
		IGraphics::CLineItem(x + w, y + h, x, y + h),
		IGraphics::CLineItem(x, y + h, x, y)};
	ms_pGraphics->TextureClear();
	ms_pGraphics->LinesBegin();
	ms_pGraphics->SetColor(Color);
	ms_pGraphics->LinesDraw(aArray, std::size(aArray));
	ms_pGraphics->LinesEnd();
}
