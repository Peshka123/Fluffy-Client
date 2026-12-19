// Opt-in local map mode. Checkpoints persist for this connected player across deaths.
void CCharacter::PeshkaTick()
{
 if(!g_Config.m_SvPeshkaPods || m_Paused || !m_Alive) return;
 const int TickNow=Server()->Tick();
 const int TileX=(int)(m_Core.m_Pos.x/32.0f);
 const int TileY=(int)(m_Core.m_Pos.y/32.0f);
 if(m_TeleCheckpoint>0)
 {
  m_pPlayer->m_PeshkaPodCheckpoint=m_TeleCheckpoint;
  if(m_DDRaceState==ERaceState::STARTED) m_pPlayer->m_PeshkaPodStartTick=m_StartTime;
 }
 if(m_DDRaceState==ERaceState::FINISHED)
 {
  m_pPlayer->m_PeshkaPodCheckpoint=0;
  m_pPlayer->m_PeshkaPodStartTick=0;
 }
 int Biome=std::clamp((TileY-32)/1000,0,11);
 const int LayerTop=32+Biome*1000;
 const bool Loading=TileX>=916 && TileX<=944 && TileY>=LayerTop+42 && TileY<=LayerTop+74;
 static const char *s_apNames[]={"GRAVEL LANDS","DEEPER GRAVEL","DRIED DESERT","WASTELAND","OVERGROWN DEPTHS","FROZEN CHASM","FUNGAL POOLS","CRYSTALLINE HOLLOW","GEOTHERMAL VENTS","WHERE WE MUST REACH","CRIMSON ASCENT","EARTH"};
 if(Loading)
 {
  if(Biome>=g_Config.m_SvPeshkaReadyLayers)
  {
   if(TickNow%Server()->TickSpeed()==0) GameServer()->SendBroadcast("THIS LAYER IS STILL UNDER CONSTRUCTION\nUse /kill to return to your last pod",m_pPlayer->GetCid());
   m_pPlayer->m_PeshkaLoadingUntil=0;m_pPlayer->m_PeshkaLoadingLayer=-1;
   return;
  }
  if(m_pPlayer->m_PeshkaLoadingLayer!=Biome || m_pPlayer->m_PeshkaLoadingUntil==0)
  {
   m_pPlayer->m_PeshkaLoadingLayer=Biome;
   m_pPlayer->m_PeshkaLoadingUntil=TickNow+2*Server()->TickSpeed();
  }
  if(TickNow>=m_pPlayer->m_PeshkaLoadingUntil)
  {
   const vec2 Destination(400*32.0f+16,(LayerTop+6)*32.0f+16);
   m_Core.m_Pos=Destination;m_Pos=Destination;m_PrevPos=Destination;m_Core.m_Vel=vec2(0,0);
   ResetHook();Unfreeze();
   m_TeleCheckpoint=Biome*4+1;
   m_pPlayer->m_PeshkaPodCheckpoint=m_TeleCheckpoint;
   m_pPlayer->m_PeshkaLoadingUntil=0;m_pPlayer->m_PeshkaLoadingLayer=-1;
   GameServer()->SendBroadcast(s_apNames[Biome],m_pPlayer->GetCid());
  }
  else if(TickNow%(Server()->TickSpeed()/2)==0)
  {
   char aText[192];
   str_format(aText,sizeof(aText),"DESCENDING TO %s\nLOADING %d...",s_apNames[Biome],(m_pPlayer->m_PeshkaLoadingUntil-TickNow+Server()->TickSpeed()-1)/Server()->TickSpeed());
   GameServer()->SendBroadcast(aText,m_pPlayer->GetCid());
  }
 }
 else
 {
  m_pPlayer->m_PeshkaLoadingUntil=0;m_pPlayer->m_PeshkaLoadingLayer=-1;
  if(TileX<820 && TickNow%(Server()->TickSpeed()/2)==0)
  {
   const int Depth=std::clamp((TileY-LayerTop)*3/10,0,300);
   char aText[192];str_format(aText,sizeof(aText),"%02d / 12  %s\nDEPTH %d / 300 m  |  POD %02d",Biome+1,s_apNames[Biome],Depth,m_pPlayer->m_PeshkaPodCheckpoint);
   GameServer()->SendBroadcast(aText,m_pPlayer->GetCid(),false);
  }
 }
}
