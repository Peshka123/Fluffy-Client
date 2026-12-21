#pragma once
#include <base/hash.h>
#include <base/str.h>
#include <base/time.h>

namespace FluffyRun
{
inline bool Enabled = false;
inline bool Authorized = false;
inline bool RunnerUnlocked = false;
inline const char *Status = "Ожидание запуска";
inline int64_t RetryAt = 0;
#if defined(CONF_FAMILY_WINDOWS)
extern "C" int fluffy_tab_verify(const char *);
#endif
inline int Verify(const char *pCode)
{
	if(time_get() < RetryAt)
		return 0;
	int Result = -1;
#if defined(CONF_FAMILY_WINDOWS)
	char aDigest[SHA256_MAXSTRSIZE];
	sha256_str(sha256(pCode, str_length(pCode)), aDigest, sizeof(aDigest));
	Result = fluffy_tab_verify(aDigest);
	for(volatile char &Byte : aDigest)
		Byte = 0;
#endif
	if(Result != 1)
		RetryAt = time_get() + time_freq();
	return Result;
}
}
