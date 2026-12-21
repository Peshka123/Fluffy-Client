#ifndef GAME_CLIENT_COMPONENTS_BESTCLIENT_PROFILE_MENU_H
#define GAME_CLIENT_COMPONENTS_BESTCLIENT_PROFILE_MENU_H

#if defined(CONF_FAMILY_WINDOWS)
#include <base/io.h>
#include <engine/client.h>
#include <engine/input.h>
#include <engine/keys.h>
#include <engine/shared/profile_import.h>
#include <engine/storage.h>
#include <engine/textrender.h>
#include <engine/warning.h>
#include <game/client/ui.h>

#include <sstream>
#include <vector>

namespace FluffyProfile
{
constexpr const char *MARKER = "fluffy_import_v1.txt";
struct CMenu
{
	bool m_Open = false;
	bool m_Startup = false;
	bool m_Result = false;
	bool m_Confirm = false;
	enum ESource { FOLDER, DDNET, NEARBY };
	ESource m_Source = DDNET;
	bool m_HasNearby = false;
	int m_First = 0;
	std::vector<std::string> m_Lines;

	void Scan(IStorage *pStorage, ESource Source)
	{
		char aPath[IO_MAX_PATH_LENGTH], aText[8192] = {};
		pStorage->GetCompletePath(IStorage::TYPE_SAVE, MARKER, aPath, sizeof(aPath));
		const int Status = fluffy_profile_preview(Source, aPath, aText, sizeof(aText), windows_pick_game_folder);
		if(!Status) // Cancelled folder selection keeps the previous preview.
			return;
		m_Source = Source;
		m_First = 0;
		m_Lines.clear();
		if(Status < 0)
		{
			m_Lines.emplace_back(aText[0] ? aText : "Не удалось прочитать список файлов");
			return;
		}
		std::istringstream Input(aText);
		for(std::string Line; std::getline(Input, Line);)
			m_Lines.push_back(Line);
	}

	void Open(IStorage *pStorage, bool Startup = false)
	{
		*this = CMenu{};
		m_Startup = Startup;
		if(Startup)
		{
			if(IOHANDLE File = pStorage->OpenFile(MARKER, IOFLAG_READ, IStorage::TYPE_SAVE))
			{
				char aText[4096] = {};
				io_read(File, aText, sizeof(aText) - 1);
				io_close(File);
				if(str_comp(aText, "done") == 0)
					return;
				if(const char *pBreak = str_find(aText, "\n"))
				{
					m_Result = true;
					m_Lines.emplace_back(aText, pBreak - aText);
					m_Lines.emplace_back(pBreak + 1);
				}
			}
		}
		if(!m_Result)
		{
			m_HasNearby = fluffy_profile_nearby();
			Scan(pStorage, m_HasNearby ? NEARBY : DDNET);
		}
		m_Open = true;
	}

	void Close(IStorage *pStorage, IClient *pClient)
	{
		if(m_Startup)
		{
			IOHANDLE File = pStorage->OpenFile(MARKER, IOFLAG_WRITE, IStorage::TYPE_SAVE);
			const bool Written = File && io_write(File, "done", 4) == 4;
			if(!File || io_close(File) != 0 || !Written)
				pClient->AddWarning(SWarning("Fluffy", "Не удалось сохранить выбор. При запуске перенос появится снова."));
		}
		m_Open = false;
	}

	void Render(CUi *pUi, ITextRender *pText, IStorage *pStorage, IClient *pClient, IInput *pInput, bool KeysEnabled)
	{
		pUi->MapScreen();
		const CUIRect Screen = *pUi->Screen();
		const ColorRGBA Old = pText->GetTextColor();
		const ColorRGBA Light(.94f,.97f,1.f,1.f), Muted(.69f,.78f,.9f,1.f), Blue(.45f,.84f,1.f,1.f);
		const ColorRGBA Ink(.025f,.055f,.1f,1.f), Gold(1.f,.8f,.55f,1.f);
		Screen.Draw(ColorRGBA(.013f,.027f,.058f,1.f), 0, 0);
		const float W = std::min(670.f, Screen.w - 24.f);
		CUIRect Box{Screen.x+(Screen.w-W)*.5f,Screen.y+(Screen.h-466.f)*.5f,W,466.f};
		Box.Draw(ColorRGBA(.048f,.088f,.155f,1.f), IGraphics::CORNER_ALL, 14.f);
		Box.VMargin(24.f, &Box);
		auto Row = [&](float Y, float H) { return CUIRect{Box.x,Box.y+Y,Box.w,H}; };
		auto Label = [&](CUIRect R, const char *pValue, float Size, ColorRGBA Color, int Align = TEXTALIGN_ML) {
			pText->TextColor(Color);
			pUi->DoLabel(&R, pValue, Size, Align, {.m_MaxWidth = R.w});
		};
		static CButtonContainer s_Buttons[9];
		auto Button = [&](int Id, CUIRect R, const char *pTitle, bool Active = false) {
			const bool Hot = pUi->MouseInside(&R);
			R.Draw(Active ? (Hot ? Light : Blue) : ColorRGBA(.1f,.2f,.34f,Hot ? 1.f : .66f), IGraphics::CORNER_ALL, 7.f);
			Label(R, pTitle, 14.f, Active ? Ink : Light, TEXTALIGN_MC);
			return pUi->DoButtonLogic(&s_Buttons[Id], 0, &R, BUTTONFLAG_LEFT) != 0;
		};
		const bool Escape = pUi->ConsumeHotkey(CUi::HOTKEY_ESCAPE);
		const bool Enter = pUi->ConsumeHotkey(CUi::HOTKEY_ENTER);
		Label(Row(17,17), "FLUFFY  /  ПРОФИЛЬ", 12, Blue);
		Label(Row(40,29), m_Result ? "Настройки загружены" : m_Confirm ? "Подтвердите перенос" : "Перенос настроек", 24, Light);
		CUIRect Left, Right;
		Row(408,38).VSplitMid(&Left, &Right, 12.f);
		if(m_Result)
		{
			Label(Row(112,29), m_Lines[0].c_str(), 19, Light);
			Label(Row(166,22), "Предыдущие файлы сохранены в папке", 15, Muted);
			Label(Row(195,22), m_Lines[1].c_str(), 14, Blue);
			Label(Row(277,22), "Стиль меню сохранён отдельно от перенесённых настроек.", 14, Muted);
			if(Button(7, Right, "Продолжить", true) || Enter || Escape)
				Close(pStorage, pClient);
		}
		else
		{
			if(!m_Confirm)
			{
				CUIRect DDNet, Folder, Sources = Row(84,36);
				if(m_HasNearby)
				{
					CUIRect Nearby;
					Sources.VSplitRight(Sources.w * .30f, &Sources, &Nearby);
					Sources.VSplitRight(8.f, &Sources, nullptr);
					if(Button(8, Nearby, "completed best", m_Source == NEARBY))
						Scan(pStorage, NEARBY);
				}
				Sources.VSplitMid(&DDNet, &Folder, 8.f);
				if(Button(0, DDNet, "DDNet из AppData", m_Source == DDNET))
					Scan(pStorage, DDNET);
				if(Button(1, Folder, "Выбрать папку игры  [F]", m_Source == FOLDER) ||
					(KeysEnabled && pInput->KeyPress(KEY_F)))
				{
					pUi->SetActiveItem(nullptr);
					pInput->MouseModeAbsolute();
					Scan(pStorage, FOLDER);
					pInput->MouseModeRelative();
				}
			}
			else
				Label(Row(84,36), "Клиент закроется, перенесёт файлы и запустится снова.", 16, Gold);
			Row(134,208).Draw(Ink, IGraphics::CORNER_ALL, 9.f);
			auto Detail = [&](float Y) {
				CUIRect R = Row(Y,20);
				R.VMargin(14.f,&R);
				return R;
			};
			const bool Ready = m_Lines.size() > 2;
			Label(Detail(145), m_Lines.empty() ? "Выберите папку профиля" : m_Lines[0].c_str(), 13, Ready ? Muted : Gold);
			if(Ready)
			{
				Label(Detail(171), m_Lines[1].c_str(), 15, Blue);
				const int Count = (int)m_Lines.size() - 2;
				if(Count > 6)
				{
					CUIRect Prev, Next, Pages;
					Detail(170).VSplitRight(118.f, nullptr, &Pages);
					Pages.VSplitLeft(30.f, &Prev, &Pages);
					Pages.VSplitRight(30.f, &Pages, &Next);
					if(Button(2, Prev, "<")) m_First = std::max(0,m_First-6);
					if(Button(3, Next, ">") && m_First + 6 < Count) m_First += 6;
					char aPage[32];
					str_format(aPage,sizeof(aPage),"%d / %d",m_First/6+1,(Count+5)/6);
					Label(Pages,aPage,12,Muted,TEXTALIGN_MC);
				}
				for(int j = 0; j < 6 && j + m_First < Count; ++j)
					Label(Detail(199.f+j*22.f), m_Lines[2+m_First+j].c_str(), 14, Light);
			}
			else
				Label(Detail(205), "Выберите папку игры с файлом .exe или папку user.", 15, Light);
			Label(Row(353,19), m_Confirm ? "Загружайте только свои CFG. Они могут содержать команды и пароли." :
				"Заменяемые файлы сохранятся в резервной копии рядом с папкой user.", 13, Muted);
			Label(Row(376,19), m_Confirm ? "Закройте другие копии игры перед переносом." :
				m_Source == DDNET ? "Для переноса ресурсов выберите папку игры с файлом .exe." :
				"Берём настройки и ресурсы из user, data и самой папки игры.", 13, Muted);
			const bool Back = Button(4, Left, m_Confirm ? "Назад" : m_Startup ? "Пропустить" : "Закрыть") || Escape;
			const bool Apply = Ready && Button(m_Confirm ? 6 : 5, Right, m_Confirm ? "Перенести и перезапустить  [Y]" : "Далее  [Enter]", true);
			if(Back)
			{
				if(m_Confirm) m_Confirm = false;
				else Close(pStorage, pClient);
			}
			else if(Ready && (Apply || (m_Confirm ? (KeysEnabled && pInput->KeyPress(KEY_Y)) : Enter)))
			{
				if(!m_Confirm) m_Confirm = true;
				else if(fluffy_profile_approve()) pClient->Restart();
			}
		}
		pText->TextColor(Old);
	}
};
inline CMenu &Menu()
{
	static CMenu s_Menu;
	return s_Menu;
}
}
#endif
#endif
