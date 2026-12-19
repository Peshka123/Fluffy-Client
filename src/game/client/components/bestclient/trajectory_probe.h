// Private QA build only. Buffered trajectory logging, not an end-to-end latency benchmark.
#include <cstdio>
#include <vector>
struct CFluffyTrajectoryProbe
{
    double m_Start = 0;
    int m_Stage = -1;
    int m_Direction = 0;
    int m_Frames = 0;
    int m_AirFrames = 0;
    int m_AirEdges = 0;
    int m_FreshFrames = 0;
    int m_FreshPredicted = 0;
    float m_MaxDistance = 0;
    std::FILE *m_pFile = nullptr;
};
static CFluffyTrajectoryProbe s_FluffyTrajectory;
static std::vector<double> s_FluffyPredictionUs;
struct CFluffyPredictionTimer
{
    int64_t m_Start = time_get_impl();
    ~CFluffyPredictionTimer() { s_FluffyPredictionUs.push_back((time_get_impl()-m_Start)*1000000.0/time_freq()); }
};
static bool FluffyTrajectoryActive()
{
    const char *pView = std::getenv("BLUEFOX_CAPTURE_VIEW");
    return pView && str_comp(pView, "trajectory") == 0;
}
static void FluffyTrajectoryUpdate(CGameClient *pGame)
{
    if(!FluffyTrajectoryActive() || pGame->Client()->State() != IClient::STATE_ONLINE || pGame->m_Snap.m_LocalClientId < 0) return;
    auto &S = s_FluffyTrajectory;
    const double Now = time_get() / (double)time_freq();
    if(S.m_Start == 0) S.m_Start = Now;
    const double Elapsed = Now - S.m_Start;
    // Let loading and the initial server-clock adjustment settle before driving input.
    const bool AirTest=std::getenv("BLUEFOX_TEST_AIR")!=nullptr;
    const int Stage = Elapsed < 2.0 ? 0 : std::min(12, 1 + (int)((Elapsed - 2.0) / (AirTest?.08:.25)));
    // Release on the next frame, exercising a press shorter than one 20 ms tick.
    if(std::getenv("BLUEFOX_TEST_CONTACT") && Stage == 9 && Stage == S.m_Stage)
        pGame->Console()->ExecuteLineStroked(0, "+jump", IConsole::CLIENT_ID_UNSPECIFIED);
    if(Stage == S.m_Stage) return;
    if(AirTest)
    {
        auto Stroke=[&](int Press,const char *pCommand){pGame->Console()->ExecuteLineStroked(Press,pCommand,IConsole::CLIENT_ID_UNSPECIFIED);};
        if(Stage==0){Stroke(0,"+right");Stroke(0,"+left");Stroke(0,"+jump");
            if(std::getenv("BLUEFOX_TEST_CONTACT"))pGame->Client()->DummyConnect();
        }
        if(Stage==1 || Stage==9){Stroke(1,"+right");Stroke(1,"+jump");}
        if(Stage==2 || Stage==5 || Stage==11)Stroke(1,"+left");
        if(Stage==3 || Stage==8 || Stage==10)Stroke(0,"+right");
        if(Stage==4 || Stage==7 || Stage==12)Stroke(0,"+left");
        if(Stage==6)Stroke(1,"+right");
        if(Stage!=1 && Stage!=9)Stroke(0,"+jump");
        static const int Expected[]={0,1,-1,-1,0,-1,1,1,0,1,0,-1,0};
        const bool Priority=g_Config.m_BcSnapTap && !pGame->m_SnapTap.IsBlockedByCommunity();
        const int Want=(!Priority && (Stage==2 || Stage==6))?0:Expected[Stage];
        const int Slot=g_Config.m_ClDummy;
        const int Actual=pGame->m_SnapTap.ResolveMovementDirection(Slot,
            pGame->m_Controls.m_aInputDirectionLeft[Slot]!=0,pGame->m_Controls.m_aInputDirectionRight[Slot]!=0,false);
        if(Actual!=Want)dbg_msg("fluffy-trajectory","FAIL: immediate air edge stage=%d actual=%d expected=%d",Stage,Actual,Want);
        ++S.m_AirEdges;
        dbg_msg("fluffy-air-edge","stage=%d resolved=%d expected=%d priority=%d",Stage,Actual,Want,(int)Priority);
        S.m_Stage=Stage;S.m_Direction=Want;
        return;
    }
    const bool ContactTest = std::getenv("BLUEFOX_TEST_CONTACT") != nullptr;
    if(ContactTest && Stage == 0) pGame->Client()->DummyConnect();
    static const int Directions[] = {0,1,0,-1,0,1,-1,0,1,1,-1,0,0};
    const int Direction = Directions[Stage];
    auto Stroke = [&](int Press, const char *pCommand) {pGame->Console()->ExecuteLineStroked(Press, pCommand, IConsole::CLIENT_ID_UNSPECIFIED);};
    if(S.m_Direction) Stroke(0, S.m_Direction > 0 ? "+right" : "+left");
    Stroke(0, "+hook"); Stroke(0, "+jump");
    if(Direction) Stroke(1, Direction > 0 ? "+right" : "+left");
    if(Stage == 8) {pGame->m_Controls.m_aMousePos[g_Config.m_ClDummy] = vec2(180,-100);Stroke(1,"+hook");}
    if(Stage == 9) Stroke(1,"+jump");
    if(ContactTest && pGame->Client()->DummyConnected())
    {
        if(Stage == 8)
        {
            const int OtherId = pGame->m_aLocalIds[!g_Config.m_ClDummy];
            if(OtherId >= 0)
                pGame->m_Controls.m_aMousePos[g_Config.m_ClDummy] = pGame->m_aClients[OtherId].m_RegularPredicted.m_Pos - pGame->m_LocalCharacterPos;
        }
        if(Stage == 10) g_Config.m_ClDummy = 1;
        if(Stage == 11) g_Config.m_ClDummy = 0;
    }
    S.m_Stage = Stage; S.m_Direction = Direction;
}
static void FluffyTrajectoryFrame(CGameClient *pGame)
{
    if(!FluffyTrajectoryActive() || !s_FluffyTrajectory.m_Start || pGame->m_Snap.m_LocalClientId < 0) return;
    auto &S = s_FluffyTrajectory;
    const double Now = time_get() / (double)time_freq();
    const auto &Data = pGame->m_aClients[pGame->m_Snap.m_LocalClientId];
    const int Tick = pGame->Client()->PredGameTick(g_Config.m_ClDummy);
    vec2 Base, Target;
    if(!BcInputs::SamplePrediction(Data.m_aPredPos, Data.m_aPredTick, Tick, pGame->Client()->PredIntraGameTick(g_Config.m_ClDummy), Base)) return;
    if(Data.m_IsPredictedLocal && pGame->m_PredictedWorld.GameTick()!=Tick)
        dbg_msg("fluffy-trajectory","FAIL: regular world tick=%d expected=%d",pGame->m_PredictedWorld.GameTick(),Tick);
    if(!pGame->GetBoundedInputSample(pGame->m_Snap.m_LocalClientId,Base,Target)) Target=pGame->GetFastInputPos(pGame->m_Snap.m_LocalClientId);
    const auto *pInput = (const CNetObj_PlayerInput *)pGame->Client()->GetInput(Tick);
    const int Committed = pInput ? pInput->m_Direction : 0;
    const int Fresh = pGame->m_Controls.m_aFastInput[g_Config.m_ClDummy].m_Direction;
    if(Committed != Fresh) {++S.m_FreshFrames;if(Data.m_Predicted.m_Input.m_Direction == Fresh) ++S.m_FreshPredicted;}
    if(std::getenv("BLUEFOX_TEST_AIR"))
        if(CCharacter *pChar=pGame->m_RegularPredictedWorld.GetCharacterById(pGame->m_Snap.m_LocalClientId))
            if(!pChar->IsGrounded()) {
                ++S.m_AirFrames;
            }
    const float Distance = length(Data.m_RenderPos-Base);
    S.m_MaxDistance = std::max(S.m_MaxDistance,Distance);++S.m_Frames;
    if(BcInputs::BoundedMode() && g_Config.m_FcInputAdPreview && Distance > g_Config.m_FcInputAdRadius / 100.f + 4.001f)
        dbg_msg("fluffy-trajectory","FAIL: distance %.6f",Distance);
    if(!S.m_pFile)
    {
        const char *pPath = std::getenv("BLUEFOX_TRACE_FILE");
        if(pPath) S.m_pFile = std::fopen(pPath,"w");
        if(S.m_pFile) std::fprintf(S.m_pFile,"time,stage,pred_tick,intra,committed_dir,fresh_dir,future_dir,base_x,base_y,target_x,target_y,render_x,render_y,correction_x,correction_y,safe_steps,freeze,tele_tick,hooked,fresh_changed,horizon_tick,preview_on,configured_ticks\n");
    }
    const vec2 Correction = Data.m_InputCorrection.OffsetAt(Now);
    if(S.m_pFile) std::fprintf(S.m_pFile,"%.6f,%d,%d,%.6f,%d,%d,%d,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%d,%d,%d,%d,%d,%d,%d,%.6f\n",Now-S.m_Start,S.m_Stage,Tick,pGame->Client()->PredIntraGameTick(g_Config.m_ClDummy),Committed,Fresh,Data.m_Predicted.m_Input.m_Direction,Base.x,Base.y,Target.x,Target.y,Data.m_RenderPos.x,Data.m_RenderPos.y,Correction.x,Correction.y,Data.m_InputHorizon.m_Steps,
        pGame->m_RegularPredictedWorld.GetCharacterById(pGame->m_Snap.m_LocalClientId)->m_FreezeTime,
        pGame->m_RegularPredictedWorld.GetCharacterById(pGame->m_Snap.m_LocalClientId)->m_LastInputTeleportTick,
        Data.m_RegularPredicted.HookedPlayer(),(int)(Committed != Fresh),Data.m_InputHorizon.m_ReferenceTick,g_Config.m_FcInputAdPreview,BcInputs::EffectiveOffsetTicks());
    if(Now-S.m_Start > 5.0)
    {
        if(S.m_pFile) {std::fclose(S.m_pFile);S.m_pFile=nullptr;}
        dbg_msg("fluffy-trajectory","mode=%d frames=%d fresh_pending=%d fresh_predicted=%d max_distance=%.6f",g_Config.m_BcInputs,S.m_Frames,S.m_FreshFrames,S.m_FreshPredicted,S.m_MaxDistance);
        if(!s_FluffyPredictionUs.empty())
        {
            std::sort(s_FluffyPredictionUs.begin(),s_FluffyPredictionUs.end());
            double Sum=0; for(double Us:s_FluffyPredictionUs) Sum+=Us;
            dbg_msg("fluffy-trajectory","prediction_us_mean=%.2f p95=%.2f calls=%d",Sum/s_FluffyPredictionUs.size(),s_FluffyPredictionUs[s_FluffyPredictionUs.size()*95/100],(int)s_FluffyPredictionUs.size());
        }
        if(std::getenv("BLUEFOX_TEST_AIR"))
            dbg_msg("fluffy-air","edges=%d airborne_frames=%d direct=%d",S.m_AirEdges,S.m_AirFrames,g_Config.m_FcAirDirect);
        pGame->Client()->Quit();
    }
}
