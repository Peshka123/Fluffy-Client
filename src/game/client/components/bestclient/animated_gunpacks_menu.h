// Included inside the Fluffy Client node. Uses its existing panel and UI scope.
auto &Packs=FluffyGunpacks::State();
if(!Packs.m_Scanned)Packs.Refresh(Storage());
Packs.Restore(Graphics(),Storage());
static int Page=0,PreviewWeapon=1;
static std::string Candidate;
static bool Initialized=false;
if(!Initialized){Candidate=g_Config.m_FcGunpack;if(!Candidate.empty())Packs.Load(Graphics(),Storage(),Candidate,Packs.m_Preview);Initialized=true;}
static CButtonContainer Rows[7],Apply,Refresh,Prev,Next,Static,Weapons[6];
CUIRect Body=Panel;Body.Margin(16.f,&Body);Body.HSplitTop(45.f,nullptr,&Body);
CUIRect Title;Body.HSplitTop(27.f,&Title,&Body);
int &Section=FluffyPet::SettingsPage();static CButtonContainer GunTab,PetTab,TailTab;
CUIRect GTab,PTab,TTab;Title.VSplitLeft(Title.w/3.f,&GTab,&Title);Title.VSplitMid(&PTab,&TTab,5.f);
if(DoButton_MenuTab(&GunTab,"Ганпаки и курсор",Section==0,&GTab,IGraphics::CORNER_ALL))Section=0;
if(DoButton_MenuTab(&PetTab,"Взаимодействия",Section==1,&PTab,IGraphics::CORNER_ALL))Section=1;
if(DoButton_MenuTab(&TailTab,"Хвостики",Section==2,&TTab,IGraphics::CORNER_ALL))Section=2;
CUIRect GlobalToggleRow,CursorToggleRow,InputOthersRow;Body.HSplitTop(24.f,&GlobalToggleRow,&Body);Body.HSplitTop(2.f,nullptr,&Body);
CUIRect HexRow;
GlobalToggleRow.VSplitLeft(GlobalToggleRow.w*.36f,&CursorToggleRow,&GlobalToggleRow);
GlobalToggleRow.VSplitMid(&InputOthersRow,&HexRow,5.f);
static CButtonContainer HexSwitch;
if(FlatButton(&HexSwitch,HexRow,g_Config.m_FcHexxedxx?"HEXXEDXX • ВКЛ":"HEXXEDXX • ВЫКЛ",g_Config.m_FcHexxedxx!=0))
	g_Config.m_FcHexxedxx^=1;
DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_FcCursorOrbit,g_Config.m_FcCursorOrbit?"Орбита курсора: вкл":"Орбита курсора: выкл",&g_Config.m_FcCursorOrbit,&CursorToggleRow,24.f);
int *pInputOthers=g_Config.m_BcInputs==BC_INPUTS_CALIGO?&g_Config.m_BcCaligoOthers:&g_Config.m_BcBestInputOthers;
static CButtonContainer InputOthersSection;
if(DoButton_Menu(&InputOthersSection,"Input Others",Section==3,&InputOthersRow))Section=3;
CUIRect StarRow; Body.HSplitTop(24.f,&StarRow,&Body);
static CButtonContainer StarButton,AvoidTab,AssistTab;
static bool AssistPage=false,RunnerPage=false,MissingKey=false;
static CButtonContainer RunnerTab;
CUIRect AvoidRow;
StarRow.VSplitLeft(StarRow.w*.45f,&StarRow,&AvoidRow);
CUIRect AssistRow,RunnerRow;AvoidRow.VSplitRight(AvoidRow.w*.30f,&AvoidRow,&RunnerRow);AvoidRow.VSplitMid(&AvoidRow,&AssistRow,4.f);
static int PreviousSection=0;
static CLineInputBuffered<64> AccessCode;
static bool InvalidCode=false;
if(Section!=5)
{
	if(AccessCode.IsActive())AccessCode.Deactivate();
	if(AccessCode.GetString()[0])AccessCode.Clear();
	InvalidCode=false;
}
if(Section<5)PreviousSection=Section;
const bool OpenRunner=FlatButton(&RunnerTab,RunnerRow,"Runner",Section>=5 && RunnerPage);
const bool OpenAssist=FlatButton(&AssistTab,AssistRow,"HookAssist",Section>=5 && AssistPage);
const bool OpenAvoid=FlatButton(&AvoidTab,AvoidRow,"Avoid Freeze",Section>=5 && !AssistPage && !RunnerPage);
if((OpenRunner && (Section<5 || !RunnerPage)) || (OpenAssist && (Section<5 || !AssistPage)) || (OpenAvoid && (Section<5 || AssistPage || RunnerPage)))
{
	Ui()->SetActiveItem(nullptr);
	AssistPage=OpenAssist;
	RunnerPage=OpenRunner;
	MissingKey=false;
	AccessCode.Clear();
	InvalidCode=false;
	Section=5;
}
if(FlatButton(&StarButton,StarRow,"Entities  /  Cursors  /  Discord",Section==4))
{
	Ui()->SetActiveItem(nullptr);
	Section=4;
}
	auto ToggleOption=[&](CButtonContainer *pId,CUIRect Rect,const char *pTitle,int &Value){
		char aTitle[128];
		str_format(aTitle,sizeof(aTitle),"%s  •  %s",pTitle,Value?"ВКЛ":"ВЫКЛ");
		Rect.Margin(1.f,&Rect);
		if(FlatButton(pId,Rect,aTitle,Value!=0))Value^=1;
	};
if(Section>=5)
{
	CUIRect Card=Body,Row,Back,Accept;
	Card.Margin(10.f,&Card);
	Card.Draw(ColorRGBA(.055f,.036f,.077f,.97f),IGraphics::CORNER_ALL,8.f);
	Card.Margin(14.f,&Card);
	auto LineText=[&](const char *pText,float Size,ColorRGBA Color,float Height){
		Card.HSplitTop(Height,&Row,&Card);
		Label(Row,pText,Size,Color);
	};
	static CButtonContainer Cancel,Confirm,Main,Ad,Hook;
	if(Section==5)
	{
		static CButtonContainer CheckCode;
		LineText(RunnerPage?"Runner • доступ по коду":AssistPage?"HookAssist • доступ по коду":"Avoid Freeze • доступ по коду",18.f,Cold,36);
		LineText("Попросить код можно у этого фурри _delmy_ (Discord)",13.f,Gold,30);
		AccessCode.SetHidden(true);
		Card.HSplitTop(30,&Row,&Card);
		if(Ui()->DoEditBox(&AccessCode,&Row,14.f))InvalidCode=false;
		LineText(MissingKey?"Локальный ключ доступа недоступен":InvalidCode?"Неверный код. Попробуйте ещё раз.":"Введите код доступа",12.f,InvalidCode?ColorRGBA(1,.55f,.42f,1):Gold,30);
		Card.HSplitTop(32,&Row,&Card);
		Row.VSplitMid(&Back,&Accept,10);
		if(FlatButton(&Cancel,Back,"Назад",false))Section=PreviousSection;
		else if(FlatButton(&CheckCode,Accept,"Продолжить",true))
		{
			const int Result=FluffyRun::Verify(AccessCode.GetString());
			MissingKey=Result<0;
			InvalidCode=Result!=1;
			AccessCode.Clear();
			if(!InvalidCode)Section=7;
		}
	}
	else if(Section==7)
	{
		LineText("Внимание • риск блокировки",18.f,ColorRGBA(1,.68f,.42f,1),38);
		LineText("Мы не поддерживаем использование автоматизации",13.f,Gold,23);
		LineText("на серверах, где она запрещена.",13.f,Gold,23);
		LineText(RunnerPage?"За использование Runner вас могут забанить.":AssistPage?"За использование HookAssist вас могут забанить.":"За использование Avoid Freeze вас могут забанить.",13.f,Cold,30);
		LineText("Перед игрой проверьте правила сервера.",12.f,Gold,24);
		Card.HSplitTop(14,nullptr,&Card);
		Card.HSplitTop(32,&Row,&Card);
		Row.VSplitMid(&Back,&Accept,10);
		if(FlatButton(&Cancel,Back,"Назад",false))Section=PreviousSection;
		if(FlatButton(&Confirm,Accept,"Понимаю риск • войти",true)){
			FluffyRun::Authorized=true;
			if(RunnerPage)FluffyRun::RunnerUnlocked=true;
			Section=RunnerPage?9:(AssistPage?8:6);
		}
	}
	else if(Section==9)
	{
		static CButtonContainer RunSwitch;
		LineText("Runner  •  Старт → Финиш",18.f,Cold,34);
		Card.HSplitTop(32,&Row,&Card);
		if(FlatButton(&RunSwitch,Row,FluffyRun::Enabled?"Остановить":"Запустить",FluffyRun::Enabled))
		{
			FluffyRun::Enabled=!FluffyRun::Enabled;
			FluffyRun::Status=FluffyRun::Enabled?"Закройте меню для старта":"Остановлен";
		}
		LineText(FluffyRun::Status,12.f,Gold,26);
		LineText("A/D, прыжок или хук возвращают ручное управление.",11.f,Cold,26);
		LineText("Команда для бинда: fc_runner_toggle",11.f,Gold,24);
		Card.HSplitTop(28,&Row,&Card);
		if(FlatButton(&Cancel,Row,"Назад",false))Section=PreviousSection;
	}
	else if(Section==8)
	{
		static CButtonContainer AssistSwitch,AutoSwitch,MaxProtection;
		Card.HSplitTop(28,&Row,&Card);
		CUIRect AssistEnable,ProtectionPreset;
		Row.VSplitMid(&AssistEnable,&ProtectionPreset,6.f);
		ToggleOption(&AssistSwitch,AssistEnable,"HookAssist",g_Config.m_FcHookAssist);
		const bool MaxActive=g_Config.m_FcHookAssist && g_Config.m_FcAutoHook &&
			g_Config.m_FcHookPixels==64 && g_Config.m_FcHookTicks==60 && g_Config.m_FcAutoHookPixel==640;
		if(FlatButton(&MaxProtection,ProtectionPreset,MaxActive?"Макс. защита • ВКЛ":"Макс. защита",MaxActive))
		{
			g_Config.m_FcHookAssist=1;
			g_Config.m_FcHookPixels=64;
			g_Config.m_FcHookTicks=60;
			g_Config.m_FcAutoHook=1;
			g_Config.m_FcAutoHookPixel=640;
		}
		auto DistanceSlider=[&](const char *pName,int &Value,int Max,bool Decimal){
			CUIRect Caption,Slider;
			Card.HSplitTop(26,&Row,&Card);
			Row.VSplitLeft(Row.w*.52f,&Caption,&Slider);
			char aValue[96];
			if(Decimal)str_format(aValue,sizeof(aValue),"%s  %.1f px",pName,Value/10.f);
			else str_format(aValue,sizeof(aValue),"%s  %d",pName,Value);
			Label(Caption,aValue,13.f,Cold);
			static CButtonContainer Minus[3],Plus[3];
			const int Index=Decimal?2:(Max==64?0:1);
			CUIRect Less,More;
			Slider.VSplitLeft(22.f,&Less,&Slider);
			Slider.VSplitRight(22.f,&Slider,&More);
			Less.Margin(2.f,&Less);More.Margin(2.f,&More);
			if(FlatButton(&Minus[Index],Less,"-",false))Value=std::max(0,Value-1);
			if(FlatButton(&Plus[Index],More,"+",false))Value=std::min(Max,Value+1);
			Slider.HMargin(5.f,&Slider);
			Value=round_to_int(Ui()->DoScrollbarH(&Value,&Slider,float(Value)/Max)*Max);
		};
		DistanceSlider("Pixels to Distance (px)",g_Config.m_FcHookPixels,64,false);
		DistanceSlider("Prediction Ticks",g_Config.m_FcHookTicks,60,false);
		Card.HSplitTop(28,&Row,&Card);
		ToggleOption(&AutoSwitch,Row,"AutoHook",g_Config.m_FcAutoHook);
		DistanceSlider("AutoHookPixel",g_Config.m_FcAutoHookPixel,640,true);
		LineText(MaxActive?"Макс. защита: ранний хук и аварийное торможение A/D.":"HookAssist имеет приоритет над Avoid Freeze. A/D остаются ручными.",11.f,Gold,23);
		Card.HSplitTop(26,&Row,&Card);
		if(FlatButton(&Cancel,Row,"Назад",false))Section=PreviousSection;
	}
	else
	{
		LineText("Avoid Freeze",18.f,Cold,32);
		Card.HSplitTop(32,&Row,&Card);ToggleOption(&Main,Row,"Защита от фриза",g_Config.m_FcAvoidFreeze);
		Card.HSplitTop(32,&Row,&Card);ToggleOption(&Ad,Row,"Автоматические A/D",g_Config.m_FcAvoidAd);
		Card.HSplitTop(32,&Row,&Card);ToggleOption(&Hook,Row,"Спасательный хук",g_Config.m_FcRescueHook);
		LineText(g_Config.m_FcAvoidFreeze?"Ты выбираешь путь. Помощь срабатывает при угрозе фриза.":"Защита выключена. A/D и хук не сработают.",12.f,Gold,32);
		Card.HSplitTop(27,&Row,&Card);
		if(FlatButton(&Cancel,Row,"Назад",false))Section=PreviousSection;
	}
	TextRender()->TextColor(OldText);return true;
}
if(Section==4)
{
	CUIRect Left,Right,Row;Body.HSplitTop(8,nullptr,&Body);Body.VSplitMid(&Left,&Right,16);
	Left.HSplitTop(26,&Row,&Left);
	static CButtonContainer StarToggle,BlockToggle,RainToggle,Play,EntitiesToggle;
	ToggleOption(&StarToggle,Row,"Созвездия",g_Config.m_FcStars);
	static CButtonContainer Pick[5],Style[4];
	const char *IceNames[]={"Фриз без автомапы","Мягкие углы","Круглые углы","Диагонали"};
	for(int I=0;I<4;I++){Left.HSplitTop(25,&Row,&Left);if(FlatButton(&Style[I],Row,IceNames[I],g_Config.m_FcAutoIce==I))g_Config.m_FcAutoIce=I;}
	DoLine_ColorPicker(&Pick[0],26,12,1,&Left,"Широко",&g_Config.m_FcEasy,color_cast<ColorRGBA>(ColorHSLA(0x70D090U,false)),false,nullptr,false);
	DoLine_ColorPicker(&Pick[1],26,12,1,&Left,"Средне",&g_Config.m_FcMedium,color_cast<ColorRGBA>(ColorHSLA(0x20F090U,false)),false,nullptr,false);
	DoLine_ColorPicker(&Pick[2],26,12,1,&Left,"Узко",&g_Config.m_FcHard,color_cast<ColorRGBA>(ColorHSLA(0xF5E090U,false)),false,nullptr,false);
	Left.HSplitTop(26,&Row,&Left);
	Ui()->DoScrollbarOption(&g_Config.m_FcRouteTransparency,&g_Config.m_FcRouteTransparency,&Row,"Прозрачность звёзд",0,100,&CUi::ms_LinearScrollbarScale,0,"%");
	Right.HSplitTop(28,&Row,&Right);
	const bool Online=Client()->State()==IClient::STATE_ONLINE && GameClient()->m_Snap.m_LocalClientId>=0;
	if(FlatButton(&Play,Row,Online?(FluffyStars::State?"Закончить Cursors":"Играть в Cursors  /  F7"):"Cursors • нужен сервер",FluffyStars::State!=0) && Online)
	{
		Ui()->SetActiveItem(nullptr);
		SetActive(false);
		Console()->ExecuteLine("fluffy_cursors", IConsole::CLIENT_ID_UNSPECIFIED);
	}
	Right.HSplitTop(24,&Row,&Right);if(FlatButton(&EntitiesToggle,Row,g_Config.m_ClOverlayEntities?"Entities  •  ВКЛ":"Entities  •  ВЫКЛ",g_Config.m_ClOverlayEntities!=0))
	{
		static int LastOpacity=100;
		if(g_Config.m_ClOverlayEntities) {LastOpacity=g_Config.m_ClOverlayEntities;g_Config.m_ClOverlayEntities=0;}
		else g_Config.m_ClOverlayEntities=LastOpacity;
	}
	Right.HSplitTop(26,&Row,&Right);Ui()->DoLabel(&Row,"Discord RPC • HTTPS / GIF",14,TEXTALIGN_ML);
	static CLineInput Url;Url.SetBuffer(g_Config.m_FcDiscordImage,sizeof(g_Config.m_FcDiscordImage));
	Right.HSplitTop(26,&Row,&Right);Ui()->DoEditBox(&Url,&Row,12);
	Right.HSplitTop(10,nullptr,&Right);
	Right.HSplitTop(26,&Row,&Right);
	ToggleOption(&BlockToggle,Row,"Автомапа блоков",g_Config.m_FcBlockMap);
	Right.HSplitTop(26,&Row,&Right);
	ToggleOption(&RainToggle,Row,"Звездопад",g_Config.m_FcMeteor);
	DoLine_ColorPicker(&Pick[3],24,12,1,&Right,"Обычные блоки",&g_Config.m_FcHookColor,color_cast<ColorRGBA>(ColorHSLA(0x9CC429U,false)),false,nullptr,false);
	DoLine_ColorPicker(&Pick[4],24,12,1,&Right,"Нехукательные блоки",&g_Config.m_FcNoHookColor,color_cast<ColorRGBA>(ColorHSLA(0xD49333U,false)),false,nullptr,false);

	TextRender()->TextColor(OldText);return true;
}
if(Section==3)
{
    CUIRect Row;Body.HSplitTop(12.f,nullptr,&Body);Body.HSplitTop(30.f,&Row,&Body);
    Ui()->DoLabel(&Row,"Настройки инпутов",18.f,TEXTALIGN_ML);
    Body.HSplitTop(32.f,&Row,&Body);
    DoButton_CheckBoxAutoVMarginAndSet(pInputOthers,*pInputOthers?"Input Others: вкл":"Input Others: выкл",pInputOthers,&Row,28.f);
    Body.HSplitTop(30.f,&Row,&Body);Ui()->DoLabel(&Row,"Опережение отображения других tee для выбранного инпута.",13.f,TEXTALIGN_ML);
    Body.HSplitTop(27.f,&Row,&Body);Ui()->DoLabel(&Row,"Настройка сохраняется после перезапуска клиента.",12.f,TEXTALIGN_ML);
    TextRender()->TextColor(OldText);return true;
}
if(Section==2)
{
    CUIRect Left,Right,Row;Body.VSplitMid(&Left,&Right,16.f);
    static CButtonContainer Shapes[4],Colors[3];
    const char *TailNames[]={"Отключить хвост","Кошачий","Лисий","Авали"};
    for(int I=0;I<4;++I){Left.HSplitTop(28,&Row,&Left);if(DoButton_Menu(&Shapes[I],TailNames[I],g_Config.m_FcTailShape==I,&Row))g_Config.m_FcTailShape=I;Left.HSplitTop(4,nullptr,&Left);}
    DoLine_ColorPicker(&Colors[0],26.f,12.f,1.f,&Left,"Основание",&g_Config.m_FcTailBase,color_cast<ColorRGBA>(ColorHSLA(0xC0B070U,false)),false,nullptr,false);
    DoLine_ColorPicker(&Colors[1],26.f,12.f,1.f,&Left,"Середина",&g_Config.m_FcTailMiddle,color_cast<ColorRGBA>(ColorHSLA(0x70D080U,false)),false,nullptr,false);
    DoLine_ColorPicker(&Colors[2],26.f,12.f,1.f,&Left,"Кончик",&g_Config.m_FcTailTip,color_cast<ColorRGBA>(ColorHSLA(0x28D0B0U,false)),false,nullptr,false);
    CUIRect Preview=Right;Preview.h=160;Preview.Draw(ColorRGBA(.045f,.035f,.075f,1),IGraphics::CORNER_ALL,8);
    const auto *pSkin=GameClient()->m_Skins.Find("default");CTeeRenderInfo Info;
    Info.Apply(pSkin);Info.m_Size=70.f;
    const vec2 TailPreviewPos(Preview.x+Preview.w*.62f,Preview.y+95.f);
    FluffyTails::Draw(Graphics(),TailPreviewPos,1.f,1.3f,1.f,g_Config.m_FcTailShape,vec2(0,0),0,FluffyTails::Seconds());
    RenderTools()->RenderTee(CAnimState::GetIdle(),&Info,EMOTE_HAPPY,vec2(1,0),TailPreviewPos);
    Right.HSplitTop(158,nullptr,&Right);Right.HSplitTop(25,&Row,&Right);Ui()->DoLabel(&Row,"Хвост виден только в твоём клиенте.",11.f,TEXTALIGN_ML);
    Right.HSplitTop(25,&Row,&Right);Ui()->DoLabel(&Row,"Сердечко рядом: реакция на 2,4 секунды.",11.f,TEXTALIGN_ML);
    Right.HSplitTop(21,&Row,&Right);Ui()->DoLabel(&Row,"В заморозке — иней, на ускорителе — блик.",11.f,TEXTALIGN_ML);
    Right.HSplitTop(21,&Row,&Right);Ui()->DoLabel(&Row,"Хвост сгибается у стен и при посадке.",11.f,TEXTALIGN_ML);
    TextRender()->TextColor(OldText);return true;
}
if(Section==1)
{
    CUIRect Row;Body.HSplitTop(28.f,&Row,&Body);
    Ui()->DoLabel(&Row,"Погладить игрока",18.f,TEXTALIGN_ML);
    Body.HSplitTop(28.f,&Row,&Body);
    DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_FcPetWhisper,"Отправлять личное сообщение при поглаживании",&g_Config.m_FcPetWhisper,&Row,24.f);
    Body.HSplitTop(25.f,&Row,&Body);Ui()->DoLabel(&Row,"Текст поглаживания",13.f,TEXTALIGN_ML);
    Body.HSplitTop(30.f,&Row,&Body);static CLineInput PetText;PetText.SetBuffer(g_Config.m_FcPetText,sizeof(g_Config.m_FcPetText));Ui()->DoEditBox(&PetText,&Row,14.f);
    Body.HSplitTop(8.f,nullptr,&Body);Body.HSplitTop(26.f,&Row,&Body);static CButtonContainer ResetPet;
    if(DoButton_Menu(&ResetPet,"Сбросить текст",0,&Row))str_copy(g_Config.m_FcPetText,"FluffyClient: {sender} погладил тебя 🐾");
    Body.HSplitTop(28.f,&Row,&Body);Ui()->DoLabel(&Row,"Подстановки: {sender} — отправитель, {target} — адресат.",12.f,TEXTALIGN_ML);
    Body.HSplitTop(28.f,&Row,&Body);Ui()->DoLabel(&Row,"Кнопка «Меню игрока»: Настройки → Управление → Fluffy client.",12.f,TEXTALIGN_ML);
    Body.HSplitTop(28.f,&Row,&Body);Ui()->DoLabel(&Row,"Три движения по голове; без уведомления — только лапка.",12.f,TEXTALIGN_ML);
    TextRender()->TextColor(OldText);return true;
}

CUIRect Left,Right;Body.VSplitMid(&Left,&Right,16.f);
CUIRect Row;
Left.HSplitTop(22.f,&Row,&Left);
if(DoButton_Menu(&Static,"Статический игровой пак",Candidate.empty(),&Row)) {Candidate.clear();Packs.m_Error.clear();}
const int PackPages=std::max(1,((int)Packs.m_Names.size()+2)/3);Page=std::clamp(Page,0,PackPages-1);
for(int i=0;i<3 && Page*3+i<(int)Packs.m_Names.size();++i) {
    Left.HSplitTop(2.f,nullptr,&Left);Left.HSplitTop(22.f,&Row,&Left);
    const auto &Name=Packs.m_Names[Page*3+i];
    if(DoButton_Menu(&Rows[i],Name.c_str(),Candidate==Name,&Row)) {
        if(Packs.Load(Graphics(),Storage(),Name,Packs.m_Preview))Candidate=Name;
    }
}
Left.HSplitTop(4.f,nullptr,&Left);Left.HSplitTop(22.f,&Row,&Left);
CUIRect L,R;Row.VSplitMid(&L,&R,4.f);
if(DoButton_Menu(&Prev,"<",0,&L))Page=std::max(0,Page-1);
if(DoButton_Menu(&Next,">",0,&R))Page=std::min(PackPages-1,Page+1);
Left.HSplitTop(3.f,nullptr,&Left);Left.HSplitTop(22.f,&Row,&Left);
if(DoButton_Menu(&Refresh,"Обновить список",0,&Row))Packs.Refresh(Storage());
static CButtonContainer HeadReset,TailReset;
DoLine_ColorPicker(&HeadReset,23.f,11.f,1.f,&Left,"Цвет головы",&g_Config.m_FcCursorOrbitHead,color_cast<ColorRGBA>(ColorHSLA(0xC080C0FFU,true)),false,nullptr,true);
DoLine_ColorPicker(&TailReset,23.f,11.f,1.f,&Left,"Цвет хвоста",&g_Config.m_FcCursorOrbitTail,color_cast<ColorRGBA>(ColorHSLA(0xC0C060FFU,true)),false,nullptr,true);
Right.HSplitTop(22.f,&Row,&Right);
char Active[160];str_format(Active,sizeof(Active),"Применён: %s",Packs.m_Active.m_Name.empty()?"статический":Packs.m_Active.m_Name.c_str());
Ui()->DoLabel(&Row,Active,11.f,TEXTALIGN_ML);
Right.HSplitTop(20.f,&Row,&Right);
const char *WeaponNames[]={"Молоток","Автомат","Дробовик","Граната","Лазер","Ниндзя"};
for(int i=0;i<6;++i) {
    CUIRect Part;Row.VSplitLeft(Row.w/(6-i),&Part,&Row);
    if(DoButton_Menu(&Weapons[i],WeaponNames[i],PreviewWeapon==i,&Part))PreviewWeapon=i;
}
Right.HSplitTop(7.f,nullptr,&Right);Right.HSplitTop(80.f,&Row,&Right);
Row.Draw(ColorRGBA(.07f,.04f,.09f,1.f),0,0);
auto Texture=Candidate.empty()?GameClient()->m_GameSkin.m_aSpriteWeapons[PreviewWeapon]:Packs.m_Preview.Texture(PreviewWeapon);
const float Ratios[]={4.f/3,2.f,4.f,3.5f,7.f/3,4.f};
if(Texture.IsValid()) {
    const float W=std::min(Row.w*.8f,140.f),H=std::min(65.f,W/Ratios[PreviewWeapon]);
    Graphics()->TextureSet(Texture);Graphics()->QuadsBegin();Graphics()->SetColor(1,1,1,1);Graphics()->QuadsSetRotation(0);
    IGraphics::CQuadItem Quad(Row.x+Row.w*.5f,Row.y+Row.h*.5f,W,H);Graphics()->QuadsDraw(&Quad,1);Graphics()->QuadsEnd();
    auto Cursor=Candidate.empty()?GameClient()->m_GameSkin.m_aSpriteWeaponCursors[PreviewWeapon]:Packs.m_Preview.Texture(PreviewWeapon,true);
    if(Cursor.IsValid()) {
        FluffyGunpacks::DrawOrbit(Graphics(),vec2(Row.x+Row.w-48.f,Row.y+Row.h*.5f),48.f,1.f,false);
        Graphics()->TextureSet(Cursor);Graphics()->QuadsBegin();Graphics()->SetColor(1,1,1,1);
        IGraphics::CQuadItem CursorQuad(Row.x+Row.w-48.f,Row.y+Row.h*.5f,48.f,48.f);Graphics()->QuadsDraw(&CursorQuad,1);Graphics()->QuadsEnd();
        FluffyGunpacks::DrawOrbit(Graphics(),vec2(Row.x+Row.w-48.f,Row.y+Row.h*.5f),48.f,1.f,true);
    }
}
Right.HSplitTop(7.f,nullptr,&Right);Right.HSplitTop(24.f,&Row,&Right);
Ui()->DoScrollbarOption(&g_Config.m_FcGunpackFps,&g_Config.m_FcGunpackFps,&Row,"Скорость",1,60,&CUi::ms_LinearScrollbarScale,0,"FPS");
Right.HSplitTop(5.f,nullptr,&Right);Right.HSplitTop(26.f,&Row,&Right);
const bool Ready=Candidate.empty() || (Candidate==Packs.m_Preview.m_Name && !Packs.m_Preview.m_Frames.empty());
if(Ready && DoButton_Menu(&Apply,"Применить",0,&Row))Packs.Apply(Graphics(),Storage(),Candidate);
Right.HSplitTop(6.f,nullptr,&Right);Right.HSplitTop(40.f,&Row,&Right);
Ui()->DoLabel(&Row,Packs.m_Error.c_str(),10.f,TEXTALIGN_ML);
TextRender()->TextColor(OldText);
