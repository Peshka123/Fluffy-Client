// Definitions are included once by menus.cpp, after its component includes.
#include "pet_message.h"

bool CMenus::PetTargetValid() const
{
    const auto *pG=GameClient();
    return Client()->State()==IClient::STATE_ONLINE && m_PetTarget>=0 && m_PetTarget<MAX_CLIENTS &&
        pG->m_Snap.m_LocalClientId==m_PetSender && pG->m_aClients[m_PetTarget].m_Active &&
        pG->m_aClients[m_PetTarget].m_PetIdentity==m_PetIdentity &&
        str_comp(pG->m_aClients[m_PetTarget].m_aName,m_aPetTargetName)==0;
}
void CMenus::PetError(const char *pText)
{
    str_copy(m_aPetError,pText);m_PetErrorUntil=time_get()+4*time_freq();
    Console()->Print(IConsole::OUTPUT_LEVEL_STANDARD,"fluffy-pet",pText);
}
void CMenus::ClosePlayerContext()
{
    m_PlayerContextOpen=false;m_PetGame=false;m_PetStrokes.Reset();Ui()->SetActiveItem(nullptr);SetActive(false);
}
void CMenus::OpenPlayerContextFor(int Target)
{
    if(Client()->State()!=IClient::STATE_ONLINE || Target<0 || Target>=MAX_CLIENTS ||
        !GameClient()->m_aClients[Target].m_Active || !GameClient()->m_Snap.m_aCharacters[Target].m_Active)
    {PetError("Игрок уже вышел или недоступен.");return;}
    m_PetTarget=Target;m_PetSender=GameClient()->m_Snap.m_LocalClientId;
    m_PetIdentity=GameClient()->m_aClients[Target].m_PetIdentity;
    str_copy(m_aPetTargetName,GameClient()->m_aClients[Target].m_aName);
    const auto View=Graphics()->MapScreenToWorld(GameClient()->m_Camera.m_Center.x,GameClient()->m_Camera.m_Center.y,100.f,100.f,100.f,0,0,Graphics()->ScreenAspect(),GameClient()->m_Camera.m_Zoom);const auto *pScreen=Ui()->Screen();
    const vec2 Pos=GameClient()->m_aClients[Target].m_RenderPos;
    const vec2 ScreenPos=(Pos-View.m_TopLeft)/View.Size()*pScreen->Size();
    m_PlayerContextPosition=ScreenPos+vec2(22.f,-30.f);
    const vec2 WindowPos=ScreenPos/pScreen->Size()*vec2(Graphics()->WindowWidth(),Graphics()->WindowHeight());
    Ui()->OnCursorMove(WindowPos.x-Ui()->UpdatedMousePos().x,WindowPos.y-Ui()->UpdatedMousePos().y);
    GameClient()->m_Motd.Clear();
    m_PetGame=false;m_PetStrokes.Reset();m_PlayerContextOpened=time_get();m_PlayerContextOpen=true;SetActive(true);GameClient()->OnRelease();
}
void CMenus::OpenPlayerContext()
{
    if(m_PlayerContextOpen){ClosePlayerContext();return;}
    if(IsActive() || GameClient()->m_Chat.IsActive() || Client()->State()!=IClient::STATE_ONLINE)return;
    vec2 Target=GameClient()->m_CursorInfo.WorldTarget();
    if(GameClient()->m_Snap.m_pLocalCharacter) {
        const vec2 Center=GameClient()->m_Camera.m_Center;
        const auto Hud=Graphics()->MapScreenToWorld(Center.x,Center.y,100,100,100,0,0,Graphics()->ScreenAspect(),1.f);
        const auto World=Graphics()->MapScreenToWorld(Center.x,Center.y,100,100,100,0,0,Graphics()->ScreenAspect(),GameClient()->m_Camera.m_Zoom);
        vec2 Visible=GameClient()->m_Controls.m_aTargetPos[g_Config.m_ClDummy];
        const vec2 Padding=Hud.Size()*.015f;
        Visible.x=std::clamp(Visible.x,Hud.m_TopLeft.x+Padding.x,Hud.m_BottomRight.x-Padding.x);
        Visible.y=std::clamp(Visible.y,Hud.m_TopLeft.y+Padding.y,Hud.m_BottomRight.y-Padding.y);
        Target=World.m_TopLeft+(Visible-Hud.m_TopLeft)/Hud.Size()*World.Size();
    }
    float Closest=28.f;int Id=-1;
    for(int i=0;i<MAX_CLIENTS;++i)
        if(i!=GameClient()->m_Snap.m_LocalClientId && GameClient()->m_aClients[i].m_Active && GameClient()->m_Snap.m_aCharacters[i].m_Active)
        {
            const float Dist=distance(Target,GameClient()->m_aClients[i].m_RenderPos);
            if(Dist<Closest){Closest=Dist;Id=i;}
        }
    if(Id<0){PetError("Под курсором нет игрока.");return;}
    OpenPlayerContextFor(Id);
}
void CMenus::PetPlayerContext()
{
    if(!m_PlayerContextOpen)return;
    if(!PetTargetValid()){PetError("Игрок вышел или его ID уже принадлежит другому игроку.");ClosePlayerContext();return;}
    if(!m_PetGame){m_PetGame=true;m_PetStrokes.Reset();return;}
    if(m_PetStrokes.m_Count<3)return;
    const int64_t Now=time_get();
    if(m_LastPetTime && Now-m_LastPetTime<time_freq()*12/10){PetError("Подожди немного перед следующим поглаживанием.");ClosePlayerContext();return;}
    if(g_Config.m_FcPetWhisper)
    {
        if(!GameClient()->m_Chat.SupportsWhisperCommand())
        {PetError("Сервер не подтвердил поддержку /w. Личное сообщение не отправлено.");ClosePlayerContext();return;}
        std::string Command;
        if(!FluffyPet::BuildWhisper(g_Config.m_FcPetText,GameClient()->m_aClients[m_PetSender].m_aName,m_aPetTargetName,Command))
        {PetError("Текст поглаживания пустой или слишком длинный.");ClosePlayerContext();return;}
        // /w is the only outbound command. Never send the payload by itself.
        GameClient()->m_Chat.SendChat(0,Command.c_str());++m_PetSent;
        m_PetPendingTarget=m_PetTarget;m_PetPending=true;m_PetPendingUntil=Now+5*time_freq();
    }
    m_aPetError[0]=0;m_PetErrorUntil=0;
    m_PetFxTarget=m_PetTarget;m_PetFxIdentity=m_PetIdentity;
    m_LastPetTime=Now;m_PetFxUntil=Now+time_freq();++m_PetEffects;
    m_PetFxPosition=GameClient()->m_aClients[m_PetTarget].m_RenderPos;
    ClosePlayerContext();
}
void CMenus::OnPetChat(int ClientId,int Team,const char *pText)
{
    if(!m_PetPending)return;
    if(Team==2 && ClientId==m_PetPendingTarget){m_PetPending=false;return;}
    if(ClientId==-1 && (str_find_nocase(pText,"invalid whisper") || str_find_nocase(pText,"unknown command") ||
        str_find_nocase(pText,"no player with") || str_find_nocase(pText,"неизвестная команда") || str_find_nocase(pText,"личные сообщения отключены") ||
        (str_find_nocase(pText,"whisper") && (str_find_nocase(pText,"disabled") || str_find_nocase(pText,"blocked") || str_find_nocase(pText,"not ")))))
    {m_PetPending=false;PetError("Сервер отклонил /w: личное сообщение не доставлено.");}
}
void CMenus::RenderPetOverlay()
{
    const int64_t Now=time_get();
    if(m_PetPending && Now>m_PetPendingUntil)
    {m_PetPending=false;PetError("Сервер не подтвердил отправку личного сообщения /w.");}
    if(Now>m_PetFxUntil && Now>m_PetErrorUntil)return;
    const auto Old=Graphics()->GetScreen();Graphics()->ClipDisable();Ui()->MapScreen();
    if(Now<m_PetFxUntil && Client()->State()==IClient::STATE_ONLINE)
    {
        vec2 World=m_PetFxPosition;if(m_PetFxTarget>=0 && m_PetFxTarget<MAX_CLIENTS && GameClient()->m_aClients[m_PetFxTarget].m_Active && GameClient()->m_aClients[m_PetFxTarget].m_PetIdentity==m_PetFxIdentity)World=GameClient()->m_aClients[m_PetFxTarget].m_RenderPos;
        const auto View=Graphics()->MapScreenToWorld(GameClient()->m_Camera.m_Center.x,GameClient()->m_Camera.m_Center.y,100.f,100.f,100.f,0,0,Graphics()->ScreenAspect(),GameClient()->m_Camera.m_Zoom);
        vec2 P=(World-View.m_TopLeft)/View.Size()*Ui()->Screen()->Size();
        const float Fade=(m_PetFxUntil-Now)/(float)time_freq();P.y-=28.f+(1-Fade)*25.f;
        Graphics()->TextureClear();Graphics()->QuadsBegin();Graphics()->SetColor(.85f,.65f,1.f,Fade);
        Graphics()->DrawCircle(P.x,P.y+4,5,24);
        for(int i=0;i<4;++i)Graphics()->DrawCircle(P.x+(i-1.5f)*4.5f,P.y-3.f-(i==1 || i==2?3.f:0.f),2.3f,16);
        Graphics()->QuadsEnd();Graphics()->SetColor(1,1,1,1);
    }
    if(Now<m_PetErrorUntil)
    {
        const auto *pScreen=Ui()->Screen();CUIRect R{pScreen->w*.15f,pScreen->h-52.f,pScreen->w*.7f,30.f};
        R.Draw(ColorRGBA(.08f,.025f,.1f,.94f),IGraphics::CORNER_ALL,5);
        Ui()->DoLabel(&R,m_aPetError,12.f,TEXTALIGN_MC);
    }
    Graphics()->MapScreen(Old);
}
void CMenus::UpdatePetStroke(float X,float Y,bool Held)
{
    if(m_PlayerContextOpen && m_PetGame && m_PetStrokes.Update(X,Y,Held))PetPlayerContext();
}
void CMenus::RenderPlayerContext()
{
    if(!PetTargetValid()){PetError("Выбранный игрок вышел или сменил имя.");ClosePlayerContext();return;}
    Ui()->StartCheck();Ui()->Update();Graphics()->ClipDisable();Ui()->MapScreen();
    if(m_PetGame)
    {
        const auto *pScreen=Ui()->Screen();
        CUIRect R{pScreen->w*.5f-150.f,pScreen->h*.5f-112.f,300.f,224.f};
        R.Draw(ColorRGBA(.065f,.035f,.09f,.98f),IGraphics::CORNER_ALL,8.f);
        CUIRect Name{R.x+12,R.y+10,R.w-24,24};Ui()->DoLabel(&Name,m_aPetTargetName,16.f,TEXTALIGN_MC);
        CTeeRenderInfo Info=GameClient()->m_aClients[m_PetTarget].m_RenderInfo;Info.m_Size=86.f;
        const vec2 Tee(R.x+R.w*.5f,R.y+104.f);
        RenderTools()->RenderTee(CAnimState::GetIdle(),&Info,EMOTE_HAPPY,vec2(1,0),Tee);
        const vec2 Head=Tee+vec2(0,-15.f);
        CUIRect Help{R.x+8,R.y+147,R.w-16,24};Ui()->DoLabel(&Help,"Зажми ЛКМ: проведи по голове ↔",13.f,TEXTALIGN_MC);
        CUIRect Bar{R.x+20,R.y+179,R.w-40,12};Bar.Draw(ColorRGBA(.12f,.09f,.17f,1),IGraphics::CORNER_ALL,4);
        CUIRect Fill=Bar;Fill.w*=m_PetStrokes.m_Count/3.f;if(Fill.w>0)Fill.Draw(ColorRGBA(.64f,.43f,.85f,1),IGraphics::CORNER_ALL,4);
        char Progress[40];str_format(Progress,sizeof(Progress),"%d / 3    •    Esc — закрыть",m_PetStrokes.m_Count);
        CUIRect Label{R.x+8,R.y+197,R.w-16,20};Ui()->DoLabel(&Label,Progress,12.f,TEXTALIGN_MC);
        if(Ui()->ConsumeHotkey(CUi::HOTKEY_ESCAPE))ClosePlayerContext();
        else UpdatePetStroke((Ui()->MousePos().x-Head.x)/31.f,(Ui()->MousePos().y-Head.y)/24.f,Ui()->MouseButton(0));
        RenderTools()->RenderCursor(Ui()->MousePos(),24.f);Ui()->FinishCheck();Ui()->ClearHotkeys();return;
    }
    const auto *pScreen=Ui()->Screen();CUIRect Panel{std::clamp(m_PlayerContextPosition.x,4.f,pScreen->w-204.f),std::clamp(m_PlayerContextPosition.y,4.f,pScreen->h-84.f),200.f,80.f};
    Panel.Draw(ColorRGBA(.065f,.035f,.09f,.97f),IGraphics::CORNER_ALL,7.f);
    CUIRect Inner=Panel;Inner.Margin(8,&Inner);CUIRect Name,Button;Inner.HSplitTop(24,&Name,&Inner);Inner.HSplitTop(28,&Button,&Inner);
    Ui()->DoLabel(&Name,m_aPetTargetName,15.f,TEXTALIGN_ML);
    const bool Hot=Ui()->MouseInside(&Button);Button.Draw(Hot?ColorRGBA(.33f,.18f,.46f,1):ColorRGBA(.18f,.10f,.25f,1),IGraphics::CORNER_ALL,4);
    Ui()->DoLabel(&Button,"Погладить",14.f,TEXTALIGN_MC);
    if(Ui()->ConsumeHotkey(CUi::HOTKEY_ESCAPE))ClosePlayerContext();
    else if(time_get()-m_PlayerContextOpened>time_freq()/8 && Ui()->MouseButtonClicked(0))
    {
        if(Hot)PetPlayerContext();else if(!Ui()->MouseInside(&Panel))ClosePlayerContext();
    }
    RenderTools()->RenderCursor(Ui()->MousePos(),24.f);Ui()->FinishCheck();Ui()->ClearHotkeys();
}
