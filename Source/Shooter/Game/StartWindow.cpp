// A real window over the whole screen from the first second on, black with the logo.
// The engine opens the game's own window late, and black until the menu is loaded. Until then there was just its small splash, which has no place in
// the taskbar and is no game window for Steam: on a handheld in full screen mode Steam then showed "Resume" as if the game were stuck behind it.
// Goes away as soon as the game has drawn its first pictures. Who plays in a window keeps the small splash.
// Tests: -StartWindow shows it in an -unattended run as well.

#include "CoreMinimal.h"

#if PLATFORM_WINDOWS && !WITH_EDITOR && !UE_SERVER

#include "HAL/PlatformTime.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/CoreDelegates.h"
#include "Misc/DelayedAutoRegister.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Windows/WindowsHWrapper.h"

namespace StartWindow
{
	static HWND Window = nullptr;
	static HBITMAP Logo = nullptr;
	static FString LogoFile;
	static FDelegateHandle Frame;
	static int32 Seen = 0;
	static constexpr UINT Leave = WM_APP + 1;

	static void Paint(HWND Wnd)
	{
		PAINTSTRUCT Info;
		HDC To = BeginPaint(Wnd, &Info);
		RECT Room;
		GetClientRect(Wnd, &Room);
		FillRect(To, &Room, (HBRUSH)GetStockObject(BLACK_BRUSH));
		BITMAP Size;
		if (Logo && GetObjectW(Logo, sizeof(Size), &Size) && Size.bmWidth > 0 && Size.bmHeight > 0)
		{
			// A bit more than half the width, in the middle; its own ground is black too
			const int32 Wide = FMath::RoundToInt(FMath::Min(Room.right * 0.56, Room.bottom * 0.62 * Size.bmWidth / Size.bmHeight)), High = Wide * Size.bmHeight / Size.bmWidth;
			HDC From = CreateCompatibleDC(To);
			HGDIOBJ Old = SelectObject(From, Logo);
			SetStretchBltMode(To, HALFTONE);
			SetBrushOrgEx(To, 0, 0, nullptr);
			StretchBlt(To, (Room.right - Wide) / 2, (Room.bottom - High) / 2, Wide, High, From, 0, 0, Size.bmWidth, Size.bmHeight, SRCCOPY);
			SelectObject(From, Old);
			DeleteDC(From);
		}
		EndPaint(Wnd, &Info);
	}

	static BOOL CALLBACK Look(HWND Wnd, LPARAM Found)
	{
		DWORD Owner = 0;
		GetWindowThreadProcessId(Wnd, &Owner);
		WCHAR Name[32] = {};
		if (Owner == GetCurrentProcessId() && IsWindowVisible(Wnd) && GetClassNameW(Wnd, Name, 32) && lstrcmpW(Name, L"UnrealWindow") == 0) { *(HWND*)Found = Wnd; return 0; }
		return 1;
	}

	static HWND Game() { HWND Found = nullptr; EnumWindows(Look, (LPARAM)&Found); return Found; }

	/** The game's window comes black and stays so for seconds while the menu loads: the logo stays in front of it, but never in front of another program or a message */
	static void StayInFront(HWND Wnd)
	{
		const HWND Theirs = Game(), Front = GetForegroundWindow();
		const bool bWant = Theirs && (Front == nullptr || Front == Theirs || Front == Wnd), bIs = (GetWindowLongW(Wnd, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
		if (bWant != bIs) SetWindowPos(Wnd, bWant ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
		// Stepping back alone would leave it above the message it steps back for
		if (!bWant && bIs && Front) SetWindowPos(Wnd, Front, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
	}

	static LRESULT CALLBACK Handle(HWND Wnd, UINT Msg, WPARAM W, LPARAM L)
	{
		switch (Msg)
		{
		case WM_PAINT: Paint(Wnd); return 0;
		case WM_ERASEBKGND: return 1;
		case WM_SETCURSOR: SetCursor(nullptr); return 1;
		case WM_TIMER: StayInFront(Wnd); return 0;
		case WM_CLOSE: return 0;            // the game cannot stop half way through loading
		case Leave: DestroyWindow(Wnd); return 0;
		case WM_DESTROY: PostQuitMessage(0); return 0;
		}
		return DefWindowProcW(Wnd, Msg, W, L);
	}

	/** On its own thread, so Windows never calls it "not responding" while the engine loads */
	static DWORD WINAPI Live(void* Ready)
	{
		SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);   // real pixels, before the engine has said so for the game
		Logo = (HBITMAP)LoadImageW(nullptr, *LogoFile, IMAGE_BITMAP, 0, 0, LR_LOADFROMFILE | LR_CREATEDIBSECTION);
		WNDCLASSEXW Kind = { sizeof(WNDCLASSEXW) };
		Kind.lpfnWndProc = Handle;
		Kind.hInstance = GetModuleHandleW(nullptr);
		Kind.hIcon = LoadIconW(Kind.hInstance, MAKEINTRESOURCEW(123));   // the game's own, the number the engine gives it
		Kind.lpszClassName = L"UrbanAssaultStart";
		RegisterClassExW(&Kind);
		MONITORINFO Screen = { sizeof(MONITORINFO) };
		GetMonitorInfoW(MonitorFromPoint(POINT{ 0, 0 }, MONITOR_DEFAULTTOPRIMARY), &Screen);
		const RECT& R = Screen.rcMonitor;
		Window = CreateWindowExW(WS_EX_APPWINDOW, Kind.lpszClassName, L"Urban Assault", WS_POPUP, R.left, R.top, R.right - R.left, R.bottom - R.top, nullptr, nullptr, Kind.hInstance, nullptr);
		if (Window)
		{
			ShowWindow(Window, SW_SHOW);
			SetForegroundWindow(Window);
			UpdateWindow(Window);
			SetTimer(Window, 1, 15, nullptr);
		}
		SetEvent((HANDLE)Ready);
		MSG Msg;
		while (Window && GetMessageW(&Msg, nullptr, 0, 0) > 0) DispatchMessageW(&Msg);
		if (Logo) DeleteObject(Logo);
		Logo = nullptr;
		return 0;
	}

	static void OnFrame()
	{
		// A few pictures late: the first ones of a new window can still be empty
		if (Game() == nullptr || ++Seen < 4) return;
		PostMessageW(Window, Leave, 0, 0);
		FCoreDelegates::OnEndFrame.Remove(Frame);
		UE_LOG(LogInit, Log, TEXT("Start window closed, the game's own is there"));
	}

	static void Open()
	{
		const TCHAR* Line = FCommandLine::Get();
		if (IsRunningCommandlet() || IsRunningDedicatedServer() || !FApp::CanEverRender() || FParse::Param(Line, TEXT("RenderOffScreen")) || FParse::Param(Line, TEXT("nosplash")) || FParse::Param(Line, TEXT("windowed"))) return;
		if (FApp::IsUnattended() && !FParse::Param(Line, TEXT("StartWindow"))) return;
		int32 Mode = 1;   // 0 exclusive, 1 borderless, 2 in a window
		if (GConfig) GConfig->GetInt(TEXT("/Script/Engine.GameUserSettings"), TEXT("FullscreenMode"), Mode, GGameUserSettingsIni);
		if (Mode == 2) return;
		LogoFile = FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("Splash/Splash.bmp"));
		HANDLE Ready = CreateEventW(nullptr, 1, 0, nullptr);
		HANDLE Thread = CreateThread(nullptr, 0, Live, Ready, 0, nullptr);
		if (Thread == nullptr) { CloseHandle(Ready); return; }
		if (WaitForSingleObject(Ready, 2000) == WAIT_OBJECT_0) CloseHandle(Ready);
		CloseHandle(Thread);
		if (Window == nullptr) return;
		FCommandLine::Append(TEXT(" -nosplash"));   // the small one would lie on top of it
		Frame = FCoreDelegates::OnEndFrame.AddStatic(&OnFrame);
		UE_LOG(LogInit, Log, TEXT("Start window open"));
	}

	static FDelayedAutoRegisterHelper Early(EDelayedRegisterRunPhase::IniSystemReady, &Open);
}

#endif
