#ifndef UNICODE
#define UNICODE
#endif
#define _WIN32_WINNT 0x0601
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <commctrl.h>
#include "session.h"
#include "diagnostics.h"
#include "desktop.h"
#include "view.h"

#include "dialogs.h"

Interface app;

Client selected_Client() {
	auto index = SendMessageW(app.clients,CB_GETCURSEL,0,0);
	if (index == CB_ERR) return Client::none;
	auto data = SendMessageW(app.clients,CB_GETITEMDATA,index,0);
	return data == CB_ERR ? Client::none : static_cast<Client>(data);
}

void update_Controls() {
	bool available = !app.busy() && app.session.phase != Phase::idle;
	bool changed = available && read_Text(app.host) != app.session.host;
	bool enabled = !changed && app.session.phase == Phase::complete && selected_Client() != Client::none;
	EnableWindow(app.clients,enabled);
	bool showUser = enabled && uses_User(selected_Client());
	ShowWindow(app.username,showUser ? SW_SHOWNA : SW_HIDE);
	EnableWindow(app.username,showUser);
	EnableWindow(app.connect,enabled);
	HMENU file = GetSubMenu(GetMenu(app.window),0);
	for (int command : {IDC_SAVE,IDC_COPY})
		EnableMenuItem(file,command,MF_BYCOMMAND|(available ? MF_ENABLED : MF_GRAYED));
	EnableWindow(app.save,available);
	EnableWindow(app.copy,available);
	EnableWindow(app.scan,!app.busy() || !app.worker.cancelled);
	SendMessageW(app.host,EM_SETREADONLY,app.busy(),0);
	SetWindowTextW(app.scan,app.busy()?labels::stop:labels::start);
	if (changed) app.notice = labels::stale;
	InvalidateRect(app.window,nullptr,FALSE);
}

void refresh_Clients() {
	SendMessageW(app.clients,CB_RESETCONTENT,0,0);
	if (app.session.phase == Phase::complete && !app.session.uncertain()) {
		for (const auto& row : app.session.results) {
			if (!row.accepted() || row.service.client == Client::none) continue;
			wstring caption = row.service.name + wstring(L"  /  ") + std::to_wstring(row.service.port);
			auto index = SendMessageW(app.clients,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(caption.c_str()));
			if (index >= 0) SendMessageW(app.clients,CB_SETITEMDATA,index,static_cast<LPARAM>(row.service.client));
		}
	}
	if (!SendMessageW(app.clients,CB_GETCOUNT,0,0))
		SendMessageW(app.clients,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(labels::noClient));
	SendMessageW(app.clients,CB_SETCURSEL,0,0);
	update_Controls();
}

void toggle_Check(int singlePort=0) {
	if (app.busy()) {
		app.worker.cancelled = true;
		debug_Event(L"Отмена проверки\n");
		update_Controls();
		return;
	}
	wstring host = read_Text(app.host);
	if (!valid_Host(host)) {
		app.notice = labels::invalid;
		SetFocus(app.host);
		InvalidateRect(app.window,nullptr,FALSE);
		return;
	}
	app.notice.clear();
	app.session = Session{};
	app.session.host = host;
	app.session.singlePort = singlePort;
	app.session.phase = Phase::running;
	app.worker.cancelled = false;
	app.worker.publish(app.session);
	app.refresh_Rows();
	refresh_Clients();
	debug_Event(L"Начало проверки\n");
	if (SetTimer(app.window,1,80,nullptr)) {
		try {
			app.worker.thread = std::thread(run_Check,std::ref(app.worker),app.session);
			return;
		} catch (const std::system_error&) {
			KillTimer(app.window,1);
		}
	}
	app.session.phase = Phase::error;
	app.session.error = labels::failure;
	update_Controls();
}

void receive_Results() {
	if (!app.busy()) return;
	auto previous = app.session.results.size();
	app.session = app.worker.read();
	if (app.busy() && app.session.results.size()==previous) return;
	app.refresh_Rows();
	if (!app.busy()) {
		KillTimer(app.window,1);
		if (app.worker.thread.joinable()) app.worker.thread.join();
		if (app.worker.cancelled) app.session.phase = Phase::stopped;
		debug_Event(L"Проверка завершена\n");
		if (app.closing) {
			DestroyWindow(app.window);
			return;
		}
		refresh_Clients();
	}
	InvalidateRect(app.window,nullptr,FALSE);
}

void handle_Action(int id,int event) {
	if (!app.connect || app.closing) return;
	if (id>=IDM_SYSTEM && id<=IDM_COMPACT) {
		if (id==IDM_COMPACT) app.preferences.compact = !app.preferences.compact;
		else app.preferences.mode = id;
		if (!app.preferences.save()) app.notice = labels::settingsError;
		app.apply_Theme();
		return;
	}
	if (id==IDM_DIRECT) {
		DirectRequest request{read_Text(app.host),0,app.busy()};
		auto action = DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(IDD_DIRECT),app.window,
			direct_Dialog,reinterpret_cast<LPARAM>(&request));
		if (action==IDC_SINGLE && !app.busy()) {
			SetWindowTextW(app.host,request.address.c_str());
			toggle_Check(request.port);
		}
		return;
	}
	if (id==IDM_LOCAL) {
		DialogBoxW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(IDD_LOCAL),app.window,local_Dialog);
		return;
	}
	if (id==IDM_EXPLAIN) {
		MessageBoxW(app.window,labels::explanation,labels::title,MB_ICONINFORMATION);
		return;
	}
	if (id==IDM_EXIT) {
		PostMessageW(app.window,WM_CLOSE,0,0);
		return;
	}
	if (id==IDC_HOST_INPUT && event==EN_CHANGE) {
		app.notice.clear();
		update_Controls();
	} else if (id==IDC_CONNECT_LISTBOX && event==CBN_SELCHANGE) {
		update_Controls();
	} else if (id==IDC_SCAN_BUTTON && event==BN_CLICKED) {
		toggle_Check();
	} else if (id==IDC_INFO_BUTTON && event==BN_CLICKED) {
		MessageBoxW(app.window,labels::details,labels::about,MB_ICONINFORMATION);
	} else if (id==IDC_CONNECT_BUTTON && IsWindowEnabled(app.connect)) {
		auto client = selected_Client();
		auto user = uses_User(client) ? read_Text(app.username) : L"";
		if (!valid_User(user)) app.notice = labels::badUser;
		else if (!launch_Client(app.window,client,app.session.address,user)) app.notice = labels::launchError;
		else app.notice.clear();
	} else if (id==IDC_SAVE && IsWindowEnabled(app.save)) {
		app.notice = save_Report(app.window,app.session.get_Report());
	} else if (id==IDC_COPY && IsWindowEnabled(app.copy)) {
		app.notice = copy_Report(app.window,app.session.get_Report()) ? labels::copied : labels::copyError;
	}
	InvalidateRect(app.window,nullptr,FALSE);
}

LRESULT CALLBACK handle_Window(HWND window,UINT message,WPARAM key,LPARAM data) {
	switch (message) {
		case WM_CREATE:
			app.window = window;
			if (!app.create()) return -1;

			refresh_Clients();
			return 0;
		case WM_GETMINMAXINFO: {
			auto bounds = reinterpret_cast<MINMAXINFO*>(data);
			bounds->ptMinTrackSize = {app.scale(700),app.scale(460)};
			return 0;
		}
		case WM_SIZE:
			if (key!=SIZE_MINIMIZED && app.connect) app.layout(LOWORD(data),HIWORD(data));
			return 0;
		case WM_SETTINGCHANGE:
		case WM_THEMECHANGED:
			if (app.connect) app.apply_Theme();
			break;
		case WM_CTLCOLOREDIT:
		case WM_CTLCOLORSTATIC:
		case WM_CTLCOLORLISTBOX: {
			auto canvas = reinterpret_cast<HDC>(key);
			SetBkColor(canvas,app.colors.surface);
			SetTextColor(canvas,app.colors.ink);
			SetDCBrushColor(canvas,app.colors.surface);
			return reinterpret_cast<LRESULT>(GetStockObject(DC_BRUSH));
		}
		case WM_ERASEBKGND: return 1;
		case WM_PAINT: {
			PAINTSTRUCT paint{};
			HDC canvas = BeginPaint(window,&paint);
			RECT bounds{};
			GetClientRect(window,&bounds);
			HDC memory = CreateCompatibleDC(canvas);
			auto bitmap = CreateCompatibleBitmap(canvas,bounds.right,bounds.bottom);
			auto old = SelectObject(memory,bitmap);
			app.paint(memory);
			BitBlt(canvas,0,0,bounds.right,bounds.bottom,memory,0,0,SRCCOPY);
			SelectObject(memory,old);
			DeleteObject(bitmap);
			DeleteDC(memory);
			EndPaint(window,&paint);
			return 0;
		}
		case WM_DRAWITEM:
			if (key==0) app.draw_Menu(*reinterpret_cast<DRAWITEMSTRUCT*>(data));
			else app.draw(*reinterpret_cast<DRAWITEMSTRUCT*>(data));
			return TRUE;
		case WM_MEASUREITEM:
			if (key==0) app.measure_Menu(*reinterpret_cast<MEASUREITEMSTRUCT*>(data));
			else reinterpret_cast<MEASUREITEMSTRUCT*>(data)->itemHeight = app.scale(26);
			return TRUE;
		case WM_COMMAND:
			handle_Action(LOWORD(key),HIWORD(key));
			return 0;
		case WM_TIMER:
			if (key==1) receive_Results();
			return 0;
		case WM_CLOSE:
			if (app.busy()) {
				app.closing = true;
				toggle_Check();
				return 0;
			}
			DestroyWindow(window);
			return 0;
		case WM_DESTROY:
			PostQuitMessage(0);
			return 0;
	}
	return DefWindowProcW(window,message,key,data);
}

#ifndef SYHARIK_TEST
int WINAPI WinMain(HINSTANCE instance,HINSTANCE,LPSTR,int show) {
	load_Debug();
	WSADATA network{};
	if (WSAStartup(MAKEWORD(2,2),&network)) {
		MessageBoxW(nullptr,labels::startupError,labels::title,MB_ICONERROR);
		return 1;
	}
	INITCOMMONCONTROLSEX controls{sizeof(controls),ICC_STANDARD_CLASSES};
	InitCommonControlsEx(&controls);
	WNDCLASSEXW type{};
	type.cbSize = sizeof(type);
	type.lpfnWndProc = handle_Window;
	type.hInstance = instance;
	type.lpszClassName = L"SyharikDPWindowClass";
	type.hCursor = LoadCursorW(nullptr,IDC_ARROW);
	type.hIcon = LoadIconW(instance,MAKEINTRESOURCEW(IDI_APPICON));
	type.hIconSm = type.hIcon;
	HDC screen = GetDC(nullptr);
	app.dpi = GetDeviceCaps(screen,LOGPIXELSY);
	ReleaseDC(nullptr,screen);
	RECT area{};
	SystemParametersInfoW(SPI_GETWORKAREA,0,&area,0);
	int width = std::min<int>(area.right-area.left,app.scale(850));
	int height = std::min<int>(area.bottom-area.top,app.scale(772));
	HWND window = nullptr;
	if (RegisterClassExW(&type)) {
		window = CreateWindowExW(0,type.lpszClassName,labels::title,WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,
			area.left+(area.right-area.left-width)/2,area.top+(area.bottom-area.top-height)/2,
			width,height,nullptr,nullptr,instance,nullptr);
	}
	int result = 1;
	if (window) {
		RECT client{};
		GetClientRect(window,&client);
		app.layout(client.right,client.bottom);
		ShowWindow(window,show);
		SetFocus(app.host);
		MSG message{};
		while ((result = GetMessageW(&message,nullptr,0,0)) > 0) {
			if (message.message==WM_KEYDOWN) {
				if (message.wParam==VK_RETURN && message.hwnd==app.host && !app.busy()) {
					toggle_Check();
					continue;
				}
				if (message.wParam==VK_RETURN && (message.hwnd==app.direct || message.hwnd==app.scan || message.hwnd==app.copy ||
					message.hwnd==app.save || message.hwnd==app.connect)) {
					SendMessageW(message.hwnd,BM_CLICK,0,0);
					continue;
				}
				if (message.wParam==VK_ESCAPE && app.busy()) {
					toggle_Check();
					continue;
				}
				if (message.wParam==VK_F2) {
					handle_Action(IDM_EXPLAIN,0);
					continue;
				}
				if ((message.wParam=='N' || message.wParam=='L') && (GetKeyState(VK_CONTROL)&0x8000)) {
					handle_Action(message.wParam=='N' ? IDM_DIRECT : IDM_LOCAL,0);
					continue;
				}
				if (message.wParam==VK_F1) {
					handle_Action(IDC_INFO_BUTTON,0);
					continue;
				}
				if (message.wParam=='C' && (GetKeyState(VK_CONTROL)&0x8000) && (GetKeyState(VK_SHIFT)&0x8000)) {
					handle_Action(IDC_COPY,0);
					continue;
				}
				if (message.wParam=='S' && (GetKeyState(VK_CONTROL)&0x8000)) {
					handle_Action(IDC_SAVE,0);
					continue;
				}
				if (message.wParam==VK_TAB) {
					SetFocus(GetNextDlgTabItem(window,GetFocus(),GetKeyState(VK_SHIFT)&0x8000));
					continue;
				}
			}
			TranslateMessage(&message);
			DispatchMessageW(&message);
		}
	} else MessageBoxW(nullptr,labels::startupError,labels::title,MB_ICONERROR);
	app.release();
	WSACleanup();
	return result;
}
#endif
