// Compiled only in a private QA build.
static void FluffyCrashCycleFrame(CGameClient *pGame)
{
    static int Frame=0, Phase=0;
    static double OnlineSince=0;
    ++Frame;
    const double Now=time_get()/(double)time_freq();
    auto Execute=[&](const char *pLine) {pGame->Console()->ExecuteLine(pLine,IConsole::CLIENT_ID_UNSPECIFIED);};
    if(Frame==10)
    {
        pGame->m_Menus.SetShowStart(false);
        pGame->m_Menus.SetMenuPage(CMenus::PAGE_INTERNET);
        Execute("fluffy_test_map_preview Mixi4");
    }
    if(Frame==30) {Execute("connect 127.0.0.1:18401");Phase=1;}
    if((Phase==1 || Phase==3) && pGame->Client()->State()==IClient::STATE_ONLINE && pGame->m_Snap.m_LocalClientId>=0)
    {
        if(OnlineSince==0) {OnlineSince=Now;dbg_msg("fluffy-crash-cycle","entered game, phase=%d",Phase);}
        if(Now-OnlineSince>1.5)
        {
            if(Phase==1)
            {
                Execute("disconnect");
                Execute("fluffy_test_map_preview Aip_X");
                Execute("connect 127.0.0.1:18401");
                OnlineSince=0;Phase=3;
            }
            else
            {
                Execute("disconnect");
                Execute("fluffy_test_map_preview Mixi4");
                dbg_msg("fluffy-crash-cycle","PASS: two entries, disconnects, cached previews; quitting");
                pGame->Client()->Quit();Phase=4;
            }
        }
    }
    if(Frame>4000) {dbg_msg("fluffy-crash-cycle","FAIL: connection cycle timeout");pGame->Client()->Quit();}
}
