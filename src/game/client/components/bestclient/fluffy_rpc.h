// Documented Discord RPC over local IPC. No user token or account API is used.
// Name overrides and HTTPS assets are supported without changing the registered app.
#include <base/windows.h>
#include <engine/shared/json.h>
#include <engine/shared/jsonwriter.h>
#include <atomic>
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cwchar>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

class CFluffyRpc
{
	std::atomic<bool> m_Stop{false};
	std::atomic<bool> m_Enabled{false};
	std::mutex m_Mutex;
	std::condition_variable m_Wake;
	std::string m_Activity;
	std::string m_Join;
	unsigned m_Generation = 0;
	std::thread m_Thread;
	static bool Transfer(HANDLE Pipe, bool Read, void *pData, DWORD Size, DWORD &Transferred)
	{
		OVERLAPPED Op{};
		Op.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
		if(!Op.hEvent) return false;
		bool Success = Read ? ReadFile(Pipe, pData, Size, &Transferred, &Op) : WriteFile(Pipe, pData, Size, &Transferred, &Op);
		if(!Success)
		{
			const DWORD Error = GetLastError();
			if(Error == ERROR_IO_PENDING)
			{
				if(WaitForSingleObject(Op.hEvent, 25) != WAIT_OBJECT_0)
					CancelIoEx(Pipe, &Op);
				// Cancellation must finish before the stack OVERLAPPED/buffer is released.
				Success = GetOverlappedResult(Pipe, &Op, &Transferred, TRUE);
				if(!Success && Read && GetLastError() == ERROR_OPERATION_ABORTED) {Transferred = 0; Success = true;}
			}
			else if(Read && Error == ERROR_NO_DATA) {Transferred = 0; Success = true;}
		}
		CloseHandle(Op.hEvent);
		return Success;
	}

	static bool WriteFrame(HANDLE Pipe, unsigned Opcode, const std::string &Payload)
	{
		std::vector<unsigned char> Frame(8 + Payload.size());
		for(int i = 0; i < 4; ++i)
		{
			Frame[i] = (Opcode >> (i * 8)) & 255;
			Frame[4 + i] = (Payload.size() >> (i * 8)) & 255;
		}
		std::copy(Payload.begin(), Payload.end(), Frame.begin() + 8);
		DWORD Written = 0;
		return Transfer(Pipe, false, Frame.data(), (DWORD)Frame.size(), Written) && Written == Frame.size();
	}
	void Run()
	{
		HANDLE Pipe = INVALID_HANDLE_VALUE;
		std::string Incoming;
		bool Ready = false, Confirmed = false;
		unsigned Sent = 0;
		auto RetryAt = std::chrono::steady_clock::now();
		auto Disconnect = [&] {
			if(Pipe != INVALID_HANDLE_VALUE) CloseHandle(Pipe);
			Pipe = INVALID_HANDLE_VALUE;
			Incoming.clear(); Ready = false; Sent = 0;
			RetryAt = std::chrono::steady_clock::now() + std::chrono::seconds(2);
		};
		while(!m_Stop)
		{
			{
				std::unique_lock<std::mutex> Lock(m_Mutex);
				m_Wake.wait_for(Lock, std::chrono::milliseconds(20));
			}
			if(!m_Enabled)
			{
				if(Pipe != INVALID_HANDLE_VALUE) Disconnect();
				continue;
			}
			if(Pipe == INVALID_HANDLE_VALUE)
			{
				if(std::chrono::steady_clock::now() < RetryAt) continue;
				for(int i = 0; i < 10 && Pipe == INVALID_HANDLE_VALUE; ++i)
				{
					wchar_t aPath[64];
					std::swprintf(aPath, std::size(aPath), L"\\\\?\\pipe\\discord-ipc-%d", i);
					Pipe = CreateFileW(aPath, GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
				}
				if(Pipe == INVALID_HANDLE_VALUE) {Disconnect(); continue;}
				// Never let Discord's pipe block the renderer or hold up shutdown.
				DWORD Mode = PIPE_READMODE_BYTE | PIPE_NOWAIT;
				if(!SetNamedPipeHandleState(Pipe, &Mode, nullptr, nullptr) ||
					!WriteFrame(Pipe, 0, "{\"v\":1,\"client_id\":\"1444576875774083133\"}"))
				{
					Disconnect(); continue;
				}
			}
			char aBuffer[4096]; DWORD Read = 0;
			if(!Transfer(Pipe, true, aBuffer, sizeof(aBuffer), Read)) {Disconnect(); continue;}
			Incoming.append(aBuffer, Read);
			bool Broken = false;
			while(Incoming.size() >= 8)
			{
				unsigned Opcode = 0, Size = 0;
				for(int i = 0; i < 4; ++i)
				{
					Opcode |= (unsigned)(unsigned char)Incoming[i] << (8 * i);
					Size |= (unsigned)(unsigned char)Incoming[4+i] << (8 * i);
				}
				if(Size > 65536) {Broken = true; break;}
				if(Incoming.size() < Size + 8) break;
				const std::string Payload = Incoming.substr(8, Size);
				Incoming.erase(0, Size + 8);
				if(Opcode == 2) {Broken = true; break;}
				if(Opcode == 3) {if(!WriteFrame(Pipe, 4, Payload)) Broken = true; continue;}
				json_value *pJson = JsonParse(Payload.data(), Payload.size());
				if(!pJson) continue;
				const char *pEvent = json_string_get(json_object_get(pJson, "evt"));
				const json_value *pData = json_object_get(pJson, "data");
				if(pEvent && str_comp(pEvent, "READY") == 0)
				{
					Ready = true;
					WriteFrame(Pipe, 1, "{\"cmd\":\"SUBSCRIBE\",\"evt\":\"ACTIVITY_JOIN\",\"args\":{},\"nonce\":\"fluffy-join\"}");
				}
				else if(pEvent && str_comp(pEvent, "ACTIVITY_JOIN") == 0)
				{
					const char *pSecret = json_string_get(json_object_get(pData, "secret"));
					if(pSecret && str_length(pSecret) < 128) {std::lock_guard<std::mutex> Lock(m_Mutex); m_Join = pSecret;}
				}
				const char *pName = json_string_get(json_object_get(pData, "name"));
				if(!Confirmed && pName && str_comp(pName, "Fluffy client") == 0)
				{
					Confirmed = true;
					dbg_msg("discord", "Fluffy client activity name accepted by Discord RPC");
				}
				if(pEvent && str_comp(pEvent, "ERROR") == 0)
					dbg_msg("discord", "RPC request failed (code %d)", json_int_get(json_object_get(pData, "code")));
				json_value_free(pJson);
			}
			if(Broken) {Disconnect(); continue;}
			std::string Activity; unsigned Generation;
			{std::lock_guard<std::mutex> Lock(m_Mutex); Activity = m_Activity; Generation = m_Generation;}
			if(Ready && Generation != Sent && !Activity.empty())
			{
				const std::string Request = "{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":" + std::to_string(GetCurrentProcessId()) + ",\"activity\":" + Activity + "},\"nonce\":\"fluffy-" + std::to_string(Generation) + "\"}";
				if(!WriteFrame(Pipe, 1, Request)) {Disconnect(); continue;}
				Sent = Generation;
			}
		}
		if(Pipe != INVALID_HANDLE_VALUE) CloseHandle(Pipe);
	}
public:
	CFluffyRpc() : m_Thread([this] {Run();}) {}
	~CFluffyRpc() {m_Stop = true; m_Wake.notify_all(); m_Thread.join();}
	void Enable(bool Enabled) {m_Enabled = Enabled; m_Wake.notify_all();}
	std::string PollJoin() {std::lock_guard<std::mutex> Lock(m_Mutex); std::string Result; Result.swap(m_Join); return Result;}
	void SetActivity(const DiscordActivity &Activity, const char *pImage)
	{
		CJsonStringWriter W;
		auto Text = [&](const char *pKey, const char *pValue) {W.WriteAttribute(pKey); W.WriteStrValue(pValue);};
		W.BeginObject();
		Text("name", "Fluffy client");
		W.WriteAttribute("type"); W.WriteIntValue(0);
		Text("details", "Fluffy client");
		if(Activity.state[0]) Text("state", Activity.state);
		if(Activity.timestamps.start)
		{
			W.WriteAttribute("timestamps"); W.BeginObject();
			W.WriteAttribute("start"); W.WriteIntValue((int)Activity.timestamps.start); W.EndObject();
		}
		W.WriteAttribute("assets"); W.BeginObject();
		Text("large_image", pImage); Text("large_text", "Fluffy client");
		if(Activity.assets.small_image[0]) Text("small_image", Activity.assets.small_image);
		if(Activity.assets.small_text[0]) Text("small_text", Activity.assets.small_text);
		W.EndObject();
		if(Activity.instance)
		{
			W.WriteAttribute("party"); W.BeginObject(); Text("id", Activity.party.id);
			W.WriteAttribute("size"); W.BeginArray(); W.WriteIntValue(std::max(1, Activity.party.size.current_size)); W.WriteIntValue(std::max(1, Activity.party.size.max_size)); W.EndArray(); W.EndObject();
			W.WriteAttribute("secrets"); W.BeginObject(); Text("join", Activity.secrets.join); W.EndObject();
		}
		W.EndObject();
		{std::lock_guard<std::mutex> Lock(m_Mutex); m_Activity = W.GetOutputString(); ++m_Generation;}
		m_Wake.notify_all();
	}
};
