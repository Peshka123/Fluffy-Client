/* Blue Fox custom build: updater intentionally disabled, including manual calls. */
#include "updater.h"
#include <base/str.h>

CUpdater::CUpdater() : m_pClient(nullptr), m_pStorage(nullptr), m_pHttp(nullptr), m_State(CLEAN), m_Percent(0)
{
	m_aStatus[0] = m_aLatestVersion[0] = m_aArchiveName[0] = m_aArchiveUrl[0] = m_aArchivePath[0] = '\0';
}
void CUpdater::Init() {}
IUpdater::EUpdaterState CUpdater::GetCurrentState() { return CLEAN; }
void CUpdater::GetCurrentFile(char *pBuf, int BufSize) { str_copy(pBuf, "Updates disabled in this custom build", BufSize); }
int CUpdater::GetCurrentPercent() { return 0; }
const char *CUpdater::GetLatestVersionString() { return ""; }
void CUpdater::CheckForUpdate() {}
void CUpdater::InitiateUpdate() {}
void CUpdater::ApplyUpdateAndRestart() {}
void CUpdater::Update() {}
