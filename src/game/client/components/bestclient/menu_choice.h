#ifndef GAME_CLIENT_COMPONENTS_BESTCLIENT_MENU_CHOICE_H
#define GAME_CLIENT_COMPONENTS_BESTCLIENT_MENU_CHOICE_H

#include <base/io.h>
#include <engine/storage.h>
#include <string_view>

namespace FluffyMenu
{
// A profile import may replace all the CFGs, including the old UI picker flag.
enum class EMode { ASK, SIMPLE, GOTHIC };
inline EMode g_Mode = EMode::ASK;
inline constexpr const char *FILE_NAME = "fluffy_menu_mode.txt";

inline void Load(IStorage *pStorage)
{
	g_Mode = EMode::ASK;
	if(IOHANDLE File = pStorage->OpenFile(FILE_NAME, IOFLAG_READ, IStorage::TYPE_SAVE))
	{
		char aData[8];
		const auto Size = io_read(File, aData, sizeof(aData));
		io_close(File);
		const std::string_view Value(aData, Size);
		if(Value == "simple")
			g_Mode = EMode::SIMPLE;
		else if(Value == "gothic")
			g_Mode = EMode::GOTHIC;
	}
}

inline bool Simple() { return g_Mode == EMode::SIMPLE; }

inline bool Select(IStorage *pStorage, EMode Mode)
{
	g_Mode = Mode;
	const char *pTemp = "fluffy_menu_mode.tmp";
	IOHANDLE File = pStorage->OpenFile(pTemp, IOFLAG_WRITE, IStorage::TYPE_SAVE);
	if(!File)
		return false;
	const std::string_view Value = Simple() ? "simple" : "gothic";
	const bool Written = io_write(File, Value.data(), Value.size()) == Value.size();
	const bool Closed = io_close(File) == 0;
	return Written && Closed && pStorage->RenameFile(pTemp, FILE_NAME, IStorage::TYPE_SAVE);
}
}
#endif
