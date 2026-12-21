#include "cursor_state.h"
// Native vector artwork. Seal positions never depend on the ring animation clock.
#ifndef GAME_CLIENT_COMPONENTS_BESTCLIENT_ATLAS_MENU_H
#define GAME_CLIENT_COMPONENTS_BESTCLIENT_ATLAS_MENU_H
#include "atlas_transition.h"
#include "menu_choice.h"
#include "profile_menu.h"
#include <engine/warning.h>
#include "pet_message.h"
#include "tee_tails.h"
#include <game/client/animstate.h>
#include "animated_gunpacks.h"
#include <cmath>


bool CMenus::RenderAtlasShell(CUIRect &MainView)
{
    auto &s_State=FluffyAtlas::State();
    static CButtonContainer s_Back, s_Animations, s_Audio, s_Close, s_HubSeals[FluffyAtlas::SEAL_COUNT];
    const int Pages[] = {SETTINGS_GENERAL,SETTINGS_TEE,SETTINGS_APPEARANCE,SETTINGS_CONTROLS,
        SETTINGS_GRAPHICS,SETTINGS_SOUND,SETTINGS_DDNET,SETTINGS_ASSETS,SETTINGS_TCLIENT,
        SETTINGS_BESTCLIENT,SETTINGS_PROFILES,SETTINGS_CONFIGS,SETTINGS_CREDITS,-1};
    const char *Names[] = {"General","Tee","Appearance","Controls","Graphics","Sound","DDNet",
        "Assets","TClient","Input profiles","Profiles","Configs","Credits","Fluffy Client"};
    const CUIRect Whole = MainView;
    const float Now = Client()->LocalTime();
    const bool Simple = FluffyMenu::Simple();
    const bool Requested = FluffyAtlas::ExternalRequest();
    FluffyAtlas::ExternalRequest()=false;
    const int CurrentPage=g_Config.m_UiSettingsPage==SETTINGS_LANGUAGE?SETTINGS_GENERAL:g_Config.m_UiSettingsPage==SETTINGS_PLAYER?SETTINGS_TEE:g_Config.m_UiSettingsPage;
    static int s_LastNativePage=-1;
    if(!Requested && ((s_State.ContentVisible() && CurrentPage != s_LastNativePage) || (Simple && !s_State.m_Open)))
        for(int i=0;i<FluffyAtlas::SEAL_COUNT;++i)
            if(CurrentPage==Pages[i] && (!s_State.m_Open || i!=s_State.m_Selected)) {s_State.Select(i);break;}
    s_LastNativePage=CurrentPage;
    const auto ReturnToNodes = [&]() {
        Ui()->SetActiveItem(nullptr);
        s_State.Return();
    };
    const auto NavigationPressed = [&](const CUIRect &Rect) {
        return !Ui()->IsPopupOpen() && Ui()->MouseInside(&Rect) && Ui()->MouseButtonClicked(0);
    };
    if(!Simple && s_State.m_Open && !Ui()->IsPopupOpen() && Ui()->ConsumeHotkey(CUi::HOTKEY_ESCAPE))
        ReturnToNodes();
    if(Simple) s_State.m_SoundEvent = 0;
    if(s_State.m_SoundEvent) {PlayAtlasSound(s_State.m_SoundEvent);s_State.m_SoundEvent=0;}
    const bool Animate = !Simple && g_Config.m_FcAtlasAnimations != 0;
    s_State.Advance(Client()->RenderFrameTime(),Animate);
    float P = s_State.Eased();
    const bool Compact = Graphics()->ScreenWidth() < 1100;
    const ColorRGBA Gold(.85f,.74f,.60f,1.f), Cold(.52f,.89f,1.f,1.f);
    const ColorRGBA OldText = TextRender()->GetTextColor();
    const ColorRGBA OldOutline = TextRender()->GetTextOutlineColor();
    TextRender()->TextOutlineColor(ColorRGBA(0,0,0,.25f));
    auto Label = [&](CUIRect Rect,const char *pText,float Size,ColorRGBA Color,int Align=TEXTALIGN_MC) {
        TextRender()->TextColor(Color); Ui()->DoLabel(&Rect,pText,Size,Align);
    };
    auto Line = [&](vec2 A,vec2 B,ColorRGBA Color) {
        Graphics()->TextureClear();Graphics()->LinesBegin();Graphics()->SetColor(Color);
        IGraphics::CLineItem Item(A.x,A.y,B.x,B.y);Graphics()->LinesDraw(&Item,1);Graphics()->LinesEnd();
    };
    auto Circle = [&](vec2 C,float X,float Y,ColorRGBA Color,float Phase=0.f,int Segments=96) {
        Graphics()->TextureClear();Graphics()->LinesBegin();Graphics()->SetColor(Color);
        for(int i=0;i<Segments;++i) {
            const float A=2*pi*i/Segments+Phase,B=2*pi*(i+1)/Segments+Phase;
            IGraphics::CLineItem L(C.x+X*std::cos(A),C.y+Y*std::sin(A),C.x+X*std::cos(B),C.y+Y*std::sin(B));
            Graphics()->LinesDraw(&L,1);
        } Graphics()->LinesEnd();
    };
    auto Border = [&](CUIRect R,ColorRGBA Color) {
        Line(vec2(R.x,R.y),vec2(R.x+R.w,R.y),Color);Line(vec2(R.x+R.w,R.y),vec2(R.x+R.w,R.y+R.h),Color);
        Line(vec2(R.x+R.w,R.y+R.h),vec2(R.x,R.y+R.h),Color);Line(vec2(R.x,R.y+R.h),vec2(R.x,R.y),Color);
    };
    auto Cross = [&](vec2 C,float R,ColorRGBA Color) {
        Line(C+vec2(0,-R),C+vec2(0,R*1.35f),Color);
        Line(C+vec2(-R*.62f,-R*.25f),C+vec2(R*.62f,-R*.25f),Color);
        for(int Sign : {-1,1}) {
            Line(C+vec2(Sign*R*.62f,-R*.25f),C+vec2(Sign*R*.43f,-R*.43f),Color);
            Line(C+vec2(Sign*R*.62f,-R*.25f),C+vec2(Sign*R*.43f,-R*.07f),Color);
        }
        Line(C+vec2(-R*.18f,R*1.15f),C+vec2(0,R*1.35f),Color);
        Line(C+vec2(R*.18f,R*1.15f),C+vec2(0,R*1.35f),Color);
    };
    auto Arch = [&](vec2 C,float RX,float RY,ColorRGBA Color) {
        Line(C+vec2(-RX,RY*.6f),C+vec2(-RX,-RY*.15f),Color);
        Line(C+vec2(RX,RY*.6f),C+vec2(RX,-RY*.15f),Color);
        for(int Side : {-1,1}) for(int Step=0;Step<12;++Step) {
            auto Point=[&](float T) {return C+vec2(Side*RX*(1.f-T*T),-RY*.15f-RY*1.15f*T);};
            Line(Point(Step/12.f),Point((Step+1)/12.f),Color);
        }
        Line(C+vec2(-RX,RY*.6f),C+vec2(RX,RY*.6f),Color);
    };
    auto Shape = [&](int Id,vec2 C,float Radius,ColorRGBA Color) {
        const int Sides[] = {8,6,4,4,8,6,3,5,8,6,4,5,12,8};
        const int N=Sides[Id]; const float Offset = Id==3 ? pi*.25f : -pi*.5f;
        Graphics()->TextureClear();Graphics()->LinesBegin();Graphics()->SetColor(Color);
        for(int j=0;j<N;++j) {
            const float A=Offset+2*pi*j/N,B=Offset+2*pi*(j+1)/N;
            IGraphics::CLineItem L(C.x+Radius*std::cos(A),C.y+Radius*std::sin(A),C.x+Radius*std::cos(B),C.y+Radius*std::sin(B));
            Graphics()->LinesDraw(&L,1);
        } Graphics()->LinesEnd();
        if(Id==0 || Id==8 || Id==12) Circle(C,Radius*.82f,Radius*.82f,Color,0,32);
        Arch(C,Radius*1.17f,Radius,ColorRGBA(Color.r,Color.g,Color.b,Color.a*.75f));
        Cross(C+vec2(0,-Radius*1.6f),Radius*.31f,Color);

    };
    auto Glyph = [&](int Id,vec2 C,float R,ColorRGBA Color) {
        auto G=[&](float X,float Y,float XX,float YY) {Line(C+vec2(X,Y)*R,C+vec2(XX,YY)*R,Color);};
        switch(Id) {
        case 0: for(int i=0;i<4;++i){float A=i*pi*.5f;Line(C+direction(A)*R*.35f,C+direction(A)*R,Color);}Circle(C,R*.3f,R*.3f,Color,0,16);break;
        case 1: Circle(C,R*.75f,R*.65f,Color,0,24);G(-.3f,-.2f,-.3f,.2f);G(.3f,-.2f,.3f,.2f);break;
        case 2: G(0,-1,1,0);G(1,0,0,1);G(0,1,-1,0);G(-1,0,0,-1);G(0,-.55f,0,.55f);break;
        case 3: G(-1,0,1,0);G(0,-1,0,1);G(-1,0,-.5f,-.4f);G(-1,0,-.5f,.4f);G(1,0,.5f,-.4f);G(1,0,.5f,.4f);G(0,-1,-.4f,-.5f);G(0,-1,.4f,-.5f);break;
        case 4: G(-1,-.7f,1,-.7f);G(1,-.7f,1,.6f);G(1,.6f,-1,.6f);G(-1,.6f,-1,-.7f);G(0,.6f,0,1);G(-.5f,1,.5f,1);break;
        case 5: G(-.55f,-1,-.55f,.15f);G(.55f,-1,.55f,.15f);G(-.55f,.15f,0,.5f);G(.55f,.15f,0,.5f);G(0,.5f,0,1.1f);break;
        case 6: G(-1,-.6f,0,-1);G(0,-1,1,-.6f);G(1,-.6f,0,1);G(0,1,-1,-.6f);G(-.4f,-.1f,0,.35f);G(0,.35f,.5f,-.4f);break;
        case 7: G(-1,-.6f,-.2f,-.6f);G(-.2f,-.6f,0,-.3f);G(0,-.3f,1,-.3f);G(1,-.3f,1,.8f);G(1,.8f,-1,.8f);G(-1,.8f,-1,-.6f);break;
        case 8: G(-.9f,-.8f,.9f,-.8f);G(0,-.8f,0,1);G(-.4f,1,.4f,1);break;
        case 9:
        {
            for(int Trail=-1;Trail<=1;++Trail)for(int j=0;j<12;++j){float X=-1.f+j/6.f,XX=X+1.f/6.f;G(X,.48f*std::sin(X*2.7f+Trail*2.f),XX,.48f*std::sin(XX*2.7f+Trail*2.f));}
            break;
        }
        case 10: Circle(C+vec2(-.35f,-.35f)*R,R*.4f,R*.4f,Color,0,20);Circle(C+vec2(.35f,-.35f)*R,R*.4f,R*.4f,Color,0,20);G(-1,1,-.7f,.4f);G(-.7f,.4f,.7f,.4f);G(.7f,.4f,1,1);break;
        case 11: for(int k=-1;k<=1;++k){G(-1,k*.65f,1,k*.65f);Circle(C+vec2(k*.4f,k*.65f)*R,R*.15f,R*.15f,Color,0,12);}break;
        case 13: G(-1,-1,-.7f,.65f);G(-.7f,.65f,0,1);G(0,1,.7f,.65f);G(.7f,.65f,1,-1);G(1,-1,.3f,-.2f);G(.3f,-.2f,-.3f,-.2f);G(-.3f,-.2f,-1,-1);G(-.4f,.3f,-.2f,.3f);G(.2f,.3f,.4f,.3f);break;
        default: G(0,-1,0,.4f);G(0,.8f,0,1);Circle(C,R,R,Color,0,24);break;
        }
    };
    auto Choose=[&](int Index) {
        s_State.Select(Index);
        if(Pages[Index]>=0) g_Config.m_UiSettingsPage=Pages[Index];
        if(Index==9) SetBestClientSettingsTab(1);
        Ui()->SetActiveItem(nullptr);
    };
    auto FlatButton=[&](CButtonContainer *pId,CUIRect R,const char *pText,bool Active) {
        const bool Hot=Ui()->MouseInside(&R) || Ui()->ActiveItem()==pId;
        R.Draw(Hot?ColorRGBA(.13f,.08f,.17f,.95f):ColorRGBA(.035f,.025f,.045f,.95f),0,0);
        Border(R,Hot?Cold:ColorRGBA(.68f,.61f,.65f,.5f));Label(R,pText,12.f,Active?Cold:ColorRGBA(.87f,.88f,.85f,1.f));
        return NavigationPressed(R);
    };
    const auto RenderFluffyPanel = [&](CUIRect Panel) -> bool {
        #include "animated_gunpacks_menu.h"
        return true;
    };
    const auto SwitchStyle = [&]() {
        Ui()->SetActiveItem(nullptr);
        if(!FluffyMenu::Select(Storage(), Simple ? FluffyMenu::EMode::GOTHIC : FluffyMenu::EMode::SIMPLE))
            Client()->AddWarning(SWarning("Fluffy", "Не удалось сохранить стиль меню. Проверьте права на папку user."));
        s_State.Return();
        s_State.Advance(0.f, false);
        s_State.m_SoundEvent = 0;
        if(FluffyPet::SettingsPage() >= 5) FluffyPet::SettingsPage() = 0;
        TextRender()->TextColor(OldText);
        TextRender()->TextOutlineColor(OldOutline);
    };
    static CButtonContainer s_Style;
#if defined(CONF_FAMILY_WINDOWS)
    const auto ImportButton = [&](CUIRect Rect) {
        static CButtonContainer s_Import;
        if(!FlatButton(&s_Import, Rect, Rect.w < 110.f ? "Перенос" : "Перенос настроек", false))
            return false;
        Ui()->SetActiveItem(nullptr);
        FluffyProfile::Menu().Open(Storage());
        TextRender()->TextColor(OldText);
        TextRender()->TextOutlineColor(OldOutline);
        return true;
    };
#endif
    if(Simple)
    {
        const char *Labels[] = {"Общие", "Tee", "Оформление", "Управление", "Графика", "Звук", "DDNet",
            "Ассеты", "TClient", "Инпуты", "Профили", "Конфиги", "Авторы", "Fluffy Client"};
        if(!s_State.m_Open) Choose(0);
        CUIRect Sidebar, Body, Search, Style;
        Whole.VSplitLeft(std::clamp(Whole.w * .17f, 122.f, 158.f), &Sidebar, &Body);
        Body.VSplitLeft(8.f, nullptr, &Body);
        Sidebar.Draw(ColorRGBA(.045f,.084f,.15f,.98f), IGraphics::CORNER_ALL, 9.f);
        Body.Draw(ColorRGBA(.045f,.081f,.14f,.95f), IGraphics::CORNER_ALL, 9.f);
        Sidebar.Margin(6.f, &Sidebar);
        Sidebar.HSplitTop(42.f, &Search, &Sidebar);
        Style = Search;
        Style.VSplitRight(42.f, &Style, &Search);
        Label(Style, "Разделы", 14.f, Cold);
        BestClientSettingsSearch::RenderCornerButton(this, Ui(), GameClient(), Input(), Search, true);
        Sidebar.HSplitBottom(34.f, &Sidebar, &Style);
#if defined(CONF_FAMILY_WINDOWS)
        CUIRect Import;
        Sidebar.HSplitBottom(33.f, &Sidebar, &Import);
        Import.HSplitTop(4.f, nullptr, &Import);
        if(ImportButton(Import)) return true;
#endif
        const float Height = Sidebar.h / FluffyAtlas::SEAL_COUNT;
        for(int i = 0; i < FluffyAtlas::SEAL_COUNT; ++i)
        {
            CUIRect Row{Sidebar.x, Sidebar.y + Height * i, Sidebar.w, Height - 2.f};
            const bool Active = s_State.m_Selected == i;
            if(Active || Ui()->MouseInside(&Row))
                Row.Draw(ColorRGBA(.12f,.46f,.71f,Active ? .74f : .28f), IGraphics::CORNER_ALL, 5.f);
            if(NavigationPressed(Row)) Choose(i);
            Row.VMargin(10.f, &Row);
            Label(Row, Labels[i], 13.f, Active ? ColorRGBA(1,1,1,1) : ColorRGBA(.79f,.87f,.95f,1.f), TEXTALIGN_ML);
        }
        Style.HSplitTop(5.f, nullptr, &Style);
        if(FlatButton(&s_Style, Style, "Готик Аркана", false))
        {
            SwitchStyle();
            return true;
        }
        s_State.Advance(0.f, false);
        s_State.m_SoundEvent = 0;
        TextRender()->TextColor(OldText);
        TextRender()->TextOutlineColor(OldOutline);
        if(s_State.m_Selected == 13)
        {
            CUIRect Title{Body.x+16.f, Body.y+12.f, Body.w-32.f, 32.f};
            Label(Title, "Fluffy Client", 19.f, Cold, TEXTALIGN_ML);
            TextRender()->TextColor(OldText);
            return RenderFluffyPanel(Body);
        }
        if(FluffyPet::SettingsPage() >= 5) FluffyPet::SettingsPage() = 0;
        g_Config.m_UiSettingsPage = Pages[s_State.m_Selected];
        s_LastNativePage = g_Config.m_UiSettingsPage;
        Body.Margin(10.f, &MainView);
        return false;
    }
    Whole.Draw(ColorRGBA(.014f,.011f,.045f,.32f),IGraphics::CORNER_ALL,10.f);
    for(int i=0;i<58;++i) {
        const float X=Whole.x+15.f+std::fmod(i*173.37f,Whole.w-30.f),Y=Whole.y+48.f+std::fmod(i*79.73f,Whole.h-63.f);
        const float A=.08f+.09f*(.5f+.5f*std::sin(i*1.2f+(Animate?Now*.2f:0.f)));
        CUIRect Star{X,Y,1.f+(i%3==0),1.f+(i%3==0)};Star.Draw(ColorRGBA(.7f,.72f,.68f,A),0,0.f);
    }
    const float Slot = std::min(142.f, (Whole.w - 424.f) / 3.f);
    CUIRect Back{Whole.x+12.f,Whole.y+11.f,Slot,27.f};
    FlatButton(&s_Back,Back,"Fluffy / Nodes",!s_State.m_Open);
    if(NavigationPressed(Back)) ReturnToNodes();
    CUIRect Motion{Whole.x+Whole.w-164.f,Whole.y+11.f,152.f,27.f};
    if(FlatButton(&s_Animations,Motion,BcLocalize(Animate?"Animations: on":"Animations: off"),Animate))
    { g_Config.m_FcAtlasAnimations^=1;s_State.Advance(0.f,g_Config.m_FcAtlasAnimations!=0);P=s_State.Eased();}
    CUIRect Audio{Whole.x+Whole.w-390.f,Whole.y+11.f,110.f,27.f};
    if(FlatButton(&s_Audio,Audio,BcLocalize(g_Config.m_FcUiSounds?"UI sound: on":"UI sound: off"),g_Config.m_FcUiSounds))
    { g_Config.m_FcUiSounds^=1;PlayAtlasSound(3);}
    CUIRect Gain{Whole.x+Whole.w-272.f,Whole.y+12.f,52.f,25.f};
    char GainText[16];str_format(GainText,sizeof(GainText),"%d%%",g_Config.m_FcUiSoundVolume);
    if(!Ui()->IsPopupOpen() && Ui()->MouseInside(&Gain) && Ui()->MouseButton(0))
        g_Config.m_FcUiSoundVolume = std::clamp((int)std::round(100.f * (Ui()->MousePos().x - Gain.x) / Gain.w), 0, 100);
    Gain.Draw(ColorRGBA(.08f,.055f,.1f,.95f),0,0);
    CUIRect Fill = Gain;
    Fill.w *= g_Config.m_FcUiSoundVolume / 100.f;
    Fill.Draw(ColorRGBA(.26f,.17f,.34f,.95f),0,0);
    Border(Gain,Gold);
    Label(Gain,GainText,11.f,ColorRGBA(1,1,1,1));
    CUIRect Search{Whole.x+Whole.w-216.f,Whole.y,52.f,50.f};
    BestClientSettingsSearch::RenderCornerButton(this,Ui(),GameClient(),Input(),Search,true);
    CUIRect Style{Back.x + Back.w + 8.f, Back.y, Slot, Back.h};
    if(FlatButton(&s_Style, Style, "Простое меню", false))
    {
        SwitchStyle();
        return true;
    }
#if defined(CONF_FAMILY_WINDOWS)
    if(ImportButton({Style.x + Style.w + 8.f, Back.y, Slot, Back.h})) return true;
#endif
    Line(vec2(Whole.x+12.f,Whole.y+48.f),vec2(Whole.x+Whole.w-12.f,Whole.y+48.f),ColorRGBA(.68f,.61f,.65f,.35f));
    const vec2 HubCenter(Whole.x+Whole.w*.5f,Whole.y+Whole.h*.55f);
    const float Clock=Animate?Now*.022f:0.f;
    auto RingPoint=[&](float Angle,float Scale) {
        return HubCenter+vec2(Whole.w*.365f*std::cos(Angle),Whole.h*.33f*std::sin(Angle))*Scale;
    };
    for(int Ring=0;Ring<4;++Ring) for(int j=0;j<120;++j) {
        const float A=2*pi*j/120.f,B=2*pi*(j+1)/120.f;
        Line(RingPoint(A,1.f-Ring*.025f),RingPoint(B,1.f-Ring*.025f),ColorRGBA(.68f,.61f,.65f,Ring==0?.62f:.18f));
    }
    for(int i=0;i<96;++i) {
        const float A=2*pi*i/96.f+Clock;
        Line(RingPoint(A,1.f),RingPoint(A,i%8==0?.955f:.982f),ColorRGBA(.68f,.61f,.65f,i%8==0?.6f:.26f));
    }
    // Etched chains and thorns at the edge of the atlas.
    for(int Side : {-1,1}) {
        const float X=Whole.x+(Side<0?8.f:Whole.w-8.f);
        Line(vec2(X,Whole.y+65.f),vec2(X,Whole.y+Whole.h-15.f),ColorRGBA(.4f,.31f,.43f,.45f));
        for(float Y=Whole.y+80.f;Y<Whole.y+Whole.h-20.f;Y+=38.f) {
            Line(vec2(X,Y-7.f),vec2(X+Side*4.f,Y),ColorRGBA(.55f,.43f,.56f,.45f));
            Line(vec2(X+Side*4.f,Y),vec2(X,Y+7.f),ColorRGBA(.55f,.43f,.56f,.45f));
        }
    }

    vec2 HubPositions[FluffyAtlas::SEAL_COUNT];
    for(int i=0;i<FluffyAtlas::SEAL_COUNT;++i) {
        if(Compact) {
            int Cols=Whole.w<720.f?3:4,Rows=(FluffyAtlas::SEAL_COUNT+Cols-1)/Cols;
            HubPositions[i]=vec2(Whole.x+(i%Cols+.5f)*Whole.w/Cols,Whole.y+95.f+(i/Cols+.5f)*(Whole.h-135.f)/Rows);
        } else {
            float A=-pi*.5f+(i<8?2*pi*i/8.f:2*pi*(i-8)/6.f);
            HubPositions[i]=HubCenter+vec2(Whole.w*(i<8?.365f:.19f)*std::cos(A),Whole.h*(i<8?.33f:.17f)*std::sin(A));
        }
    }
    const int SelectedIndex=s_State.m_Selected;
    const vec2 Anchor=HubPositions[SelectedIndex];
    const float BloomW=std::min(740.f,Whole.w-36.f),BloomH=Whole.h-110.f;
    const float BloomLeft=std::clamp(Anchor.x-BloomW*.5f,Whole.x+18.f,Whole.x+Whole.w-BloomW-18.f);
    const float BloomTop=Whole.y+76.f;
    CUIRect Panel{mix(Anchor.x-27.f,BloomLeft,P),mix(Anchor.y-27.f,BloomTop,P),
        mix(54.f,BloomW,P),mix(54.f,BloomH,P)};
    const bool Covered=P>0.f && Ui()->MouseInside(&Panel);
    static int s_LastHover=-1;static float s_LastHoverSound=-1.f;
    int HoverNow=-1;
    bool ChoseNode = false;
    for(int i=0;i<FluffyAtlas::SEAL_COUNT;++i) {
        if(i==SelectedIndex && P>0.f) continue;
        const vec2 C=HubPositions[i];
        const float Radius=20.f,FontSize=12.f;
        const float HitWidth=Compact?std::min(142.f,Whole.w/(Whole.w<720.f?3.f:4.f)):142.f;
        CUIRect Hit{C.x-HitWidth*.5f,C.y-Radius*1.9f,HitWidth,Radius*3.45f+18.f};
        // Keep only fully visible seals interactive as the selected one unfolds.
        if(P>0.f && C.x+Radius*1.35f>Panel.x && C.x-Radius*1.35f<Panel.x+Panel.w &&
            C.y+Radius*1.35f>Panel.y && C.y-Radius*1.35f<Panel.y+Panel.h)
            continue;
        const bool Hot=!Covered && (Ui()->MouseInside(&Hit)||Ui()->ActiveItem()==&s_HubSeals[i]);
        if(Hot)HoverNow=i;
        const bool Selected=s_State.m_Selected==i && s_State.m_Open;
        ColorRGBA Tint=Hot||Selected?Cold:Gold;
        CUIRect Plate{C.x-Radius*1.35f,C.y-Radius*1.35f,Radius*2.7f,Radius*2.7f};
        if(Hot || Selected)
            Circle(C,Radius*1.48f,Radius*1.48f,ColorRGBA(.42f,.83f,1.f,.55f),0,40);
        Plate.Draw(Hot||Selected ? ColorRGBA(.085f,.18f,.31f,1.f) : ColorRGBA(.037f,.043f,.105f,1.f),IGraphics::CORNER_ALL,Radius);
        Shape(i,C,Radius,Tint);Glyph(i,C,Radius*.46f,Tint);
        CUIRect Name{Hit.x,C.y+Radius*1.55f,HitWidth,16.f};
        if(P>0.f && Name.y<Panel.y+Panel.h && Name.y+Name.h>Panel.y) {
            const float Start=Name.x,End=Name.x+Name.w;
            if(C.x>Panel.x+Panel.w) Name.x=std::max(Start,Panel.x+Panel.w+3.f);
            Name.w=(C.x<Panel.x?std::min(End,Panel.x-3.f):End)-Name.x;
        }
        Label(Name,i==9||i==13?BcLocalize(Names[i]):Localize(Names[i]),FontSize,Selected?Cold:ColorRGBA(.87f,.84f,.88f,1.f));
        if(Hot) {CUIRect Mark{C.x-12.f,Name.y+16.f,24.f,1.f};Mark.Draw(Cold,0,0.f);}
        if(!Covered && !ChoseNode && NavigationPressed(Hit)) { Choose(i); ChoseNode = true; }
    }
    if(HoverNow>=0 && HoverNow!=s_LastHover && Now-s_LastHoverSound>.12f && !Ui()->IsPopupOpen())
    {PlayAtlasSound(0);s_LastHoverSound=Now;}
    s_LastHover=HoverNow;
    const vec2 Rose=HubCenter;
    const float RoseRadius=74.f;
    Circle(Rose,RoseRadius,RoseRadius,ColorRGBA(.6f,.49f,.65f,.2f));
    Circle(Rose,RoseRadius*.92f,RoseRadius*.92f,ColorRGBA(.6f,.49f,.65f,.12f));
    for(int Petal=0;Petal<8;++Petal) {
        const float A=Petal*pi*.25f;
        const vec2 Tip=Rose+direction(A)*RoseRadius;
        const vec2 L=Rose+direction(A-.26f)*RoseRadius*.47f,R=Rose+direction(A+.26f)*RoseRadius*.47f;
        Line(Rose,L,ColorRGBA(.6f,.49f,.65f,.15f));Line(L,Tip,ColorRGBA(.6f,.49f,.65f,.23f));
        Line(Tip,R,ColorRGBA(.6f,.49f,.65f,.23f));Line(R,Rose,ColorRGBA(.6f,.49f,.65f,.15f));
    }
    Cross(Rose+vec2(0,-RoseRadius-9.f),5.f,ColorRGBA(.76f,.67f,.8f,.8f));
    CUIRect ArcanaTitle{Rose.x-100.f,Rose.y-14.f,200.f,26.f};
    Label(ArcanaTitle,"A R C A N A",mix(24.f,18.f,P),ColorRGBA(.84f,.78f,.87f,1.f-P*.85f));
    if(P==0.f) {
        ArcanaTitle.y+=29.f;ArcanaTitle.h=13.f;
        Label(ArcanaTitle,"FLUFFY  /  XIV",9.f,ColorRGBA(.6f,.47f,.71f,1.f));
    }
    if(P>0.f && !ChoseNode) {
        if(!ChoseNode && !Covered && Ui()->MousePos().y>Whole.y+52.f && NavigationPressed(Whole))
            ReturnToNodes();
        Panel.Draw4(ColorRGBA(.066f,.064f,.14f,P),ColorRGBA(.034f,.066f,.12f,P),
            ColorRGBA(.016f,.022f,.052f,P),ColorRGBA(.031f,.022f,.063f,P),0,0.f);
        const vec2 Center(Panel.x+Panel.w*.5f,Panel.y+Panel.h*.5f);
        const vec2 Icon=mix(Anchor,vec2(Panel.x+30.f,Panel.y+28.f),P);
        const float Cut=mix(15.f,12.f,P);
        const vec2 Half(Panel.w*.5f,Panel.h*.5f);
        for(int X : {-1,1}) for(int Y : {-1,1}) {
            const vec2 Corner=Center+vec2(X*Half.x,Y*Half.y);
            const vec2 A=Corner-vec2(X*Cut,0),B=Corner-vec2(0,Y*Cut);
            Line(A,B,Cold);
            Line(A,vec2(Center.x,Corner.y),Gold);
            Line(B,vec2(Corner.x,Center.y),Gold);
            if(P>.6f) Cross(Corner-vec2(7.f*X,7.f*Y),4.f,Gold);
        }
        Shape(SelectedIndex,Icon,mix(20.f,16.f,P),Cold);
        Glyph(SelectedIndex,Icon,8.5f,Cold);
        CUIRect Fold{Icon.x-22.f,Icon.y-22.f,44.f,44.f};
        if(!ChoseNode && NavigationPressed(Fold)) ReturnToNodes();
        if(s_State.ContentVisible()) {
            CUIRect Heading{Panel.x+58.f,Panel.y+14.f,Panel.w-110.f,24.f};
            Label(Heading,SelectedIndex==13?BcLocalize("Fluffy Client functions"):SelectedIndex==9?BcLocalize("Input profiles"):Localize(Names[SelectedIndex]),17.f,ColorRGBA(.91f,.89f,1.f,1.f),TEXTALIGN_ML);
            CUIRect Close{Panel.x+Panel.w-44.f,Panel.y+13.f,28.f,26.f};
            if(FlatButton(&s_Close,Close,"-",false)) ReturnToNodes();
            Line(vec2(Panel.x+52.f,Panel.y+48.f),vec2(Panel.x+Panel.w-14.f,Panel.y+48.f),ColorRGBA(.68f,.61f,.85f,.38f));
        }
    }
    if(P==0.f) {
        CUIRect Hint{Whole.x+15.f,Whole.y+Whole.h-24.f,Whole.w-30.f,16.f};
        Label(Hint,BcLocalize("Choose a seal to expand Arcana"),11.f,ColorRGBA(.5f,.62f,.69f,1.f));
    }
    TextRender()->TextColor(OldText);TextRender()->TextOutlineColor(OldOutline);
    if((s_State.m_Selected!=13 || !s_State.m_Open) && FluffyPet::SettingsPage()>=5)
        FluffyPet::SettingsPage()=0;
    if(ChoseNode || !s_State.ContentVisible()) return true;
    if(s_State.m_Selected==13)
    {
        return RenderFluffyPanel(Panel);
    }
    g_Config.m_UiSettingsPage=Pages[s_State.m_Selected];
    s_LastNativePage = g_Config.m_UiSettingsPage;
    MainView=Panel; MainView.Margin(12.f,&MainView);MainView.HSplitTop(43.f,nullptr,&MainView);
    return false;
}
#endif
