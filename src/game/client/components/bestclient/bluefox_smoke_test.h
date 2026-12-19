// Compiled only when BLUEFOX_SMOKE_TEST=ON. No instrumentation in release binaries.
#include <cstdlib>
#include "trajectory_probe.h"
#include "crash_cycle_probe.h"

static void FluffyInputLatencyProbe(CGameClient *pGame)
{
	FluffyTrajectoryUpdate(pGame);
	const char *pView = std::getenv("BLUEFOX_CAPTURE_VIEW");
	if(!pView || str_comp(pView, "latency") != 0 || pGame->Client()->State() != IClient::STATE_ONLINE || pGame->m_Snap.m_LocalClientId < 0)
		return;
	static int64_t Start = time_get(), EventTime = 0, NextEvent = Start + time_freq() / 2;
	static int Count = 0, Direction = -1;
	static bool Waiting = false, Done = false;
	static float Sum = 0, Maximum = 0, DistanceMaximum = 0;
	if(Done) return;
	const int64_t Now = time_get();
	const auto &Data = pGame->m_aClients[pGame->m_Snap.m_LocalClientId];
	if(Data.m_RealHitboxValid)
		DistanceMaximum = std::max(DistanceMaximum, length(Data.m_RenderPos - Data.m_RealHitboxPos));
	if(Waiting)
	{
		const auto *pInput = (const CNetObj_PlayerInput *)pGame->Client()->GetInput(pGame->Client()->PredGameTick(g_Config.m_ClDummy));
		if(pInput && pInput->m_Direction == Direction && Data.m_Predicted.m_Input.m_Direction == Direction)
		{
			const float Ms = (Now - EventTime) * 1000.0f / time_freq();
			Sum += Ms; Maximum = std::max(Maximum, Ms); ++Count; Waiting = false;
			if(Count == 16)
			{
				Done = true;
				dbg_msg("fluffy-latency", "immediate=%d mode=%d samples=%d mean_ms=%.3f max_ms=%.3f prediction_ms=%d hitbox_max=%.3f", g_Config.m_FcImmediateInput, g_Config.m_BcInputs, Count, Sum / Count, Maximum, pGame->Client()->GetPredictionTime(), DistanceMaximum);
				pGame->Client()->Quit();
			}
		}
	}
	if(!Waiting && !Done && Now >= NextEvent)
	{
		pGame->Console()->ExecuteLineStroked(0, Direction > 0 ? "+right" : "+left", IConsole::CLIENT_ID_UNSPECIFIED);
		Direction = -Direction;
		pGame->Console()->ExecuteLineStroked(1, Direction > 0 ? "+right" : "+left", IConsole::CLIENT_ID_UNSPECIFIED);
		EventTime = Now; NextEvent = Now + time_freq() * 97 / 1000; Waiting = true;
	}
}

static void BlueFoxSmokeTestFrame(CGameClient *pGame)
{
	static int s_Frame = 0;
	static float s_MaxDistance = 0.0f;
	static int s_CheckedFrames = 0;
	const char *pView = std::getenv("BLUEFOX_CAPTURE_VIEW");
	if(!pView) return;
	if(str_comp(pView,"crashcycle")==0) {FluffyCrashCycleFrame(pGame);return;}
	if(FluffyTrajectoryActive()) {FluffyTrajectoryFrame(pGame); return;}
	++s_Frame;
	if(str_comp(pView, "latency") == 0)
	{
		if(s_Frame > 3000) {dbg_msg("fluffy-latency", "FAIL: input/prediction timeout"); pGame->Client()->Quit();}
		return;
	}
	const bool GameView = str_comp(pView, "game") == 0;
	if(!GameView && s_Frame == 10 && str_comp(pView, "inputs") == 0)
	{
		g_Config.m_UiSettingsPage = CMenus::SETTINGS_BESTCLIENT;
		pGame->m_Menus.SetBestClientSettingsTab(1);
		pGame->m_Menus.SetShowStart(false);
		pGame->m_Menus.SetMenuPage(CMenus::PAGE_SETTINGS);
		pGame->m_Menus.SetActive(true);
	}
	if(GameView && pGame->Client()->State() == IClient::STATE_ONLINE && pGame->m_Snap.m_LocalClientId >= 0)
	{
		const auto &Data = pGame->m_aClients[pGame->m_Snap.m_LocalClientId];
		if(Data.m_RealHitboxValid && Data.m_IsPredictedLocal)
		{
			const float Distance = length(Data.m_RenderPos - Data.m_RealHitboxPos);
			s_MaxDistance = std::max(s_MaxDistance, Distance);
			++s_CheckedFrames;
			if(Distance >= 32.0f / 3.0f)
				dbg_msg("bluefox-test", "FAIL: visual offset %.6f", Distance);
		}
		if(s_Frame == 100) pGame->Console()->ExecuteLineStroked(1, "+right", IConsole::CLIENT_ID_UNSPECIFIED);
		if(s_Frame == 160)
		{
			pGame->Console()->ExecuteLineStroked(0, "+right", IConsole::CLIENT_ID_UNSPECIFIED);
			pGame->Console()->ExecuteLineStroked(1, "+left", IConsole::CLIENT_ID_UNSPECIFIED);
			pGame->Console()->ExecuteLineStroked(1, "+jump", IConsole::CLIENT_ID_UNSPECIFIED);
		}
		if(s_Frame == 180) pGame->Console()->ExecuteLineStroked(0, "+jump", IConsole::CLIENT_ID_UNSPECIFIED);
		if(s_Frame == 230) pGame->Console()->ExecuteLineStroked(0, "+left", IConsole::CLIENT_ID_UNSPECIFIED);
	}
	if(s_Frame == 240)
	{
		pGame->Graphics()->TakeScreenshot("bluefox-qa");
	}
	if(s_Frame == 300)
	{
		dbg_msg("bluefox-test", "mode=%d view=%s checked_frames=%d max_hitbox_distance=%.6f limit=10.666667", g_Config.m_BcInputs, pView, s_CheckedFrames, s_MaxDistance);
		pGame->Client()->Quit();
	}
}
