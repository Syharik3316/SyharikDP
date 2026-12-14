#pragma once
#include <winnetwk.h>
#include <bitset>

extern Interface app;

// Цвета диалога берутся из той же палитры, что и у главного окна.
inline INT_PTR dialog_Color(HWND dialog,UINT message,WPARAM key,LPARAM data) {
	if (message==WM_INITDIALOG) {
		BOOL dark = app.colors.surface==night.surface;
		DwmSetWindowAttribute(dialog,20,&dark,sizeof(dark));
	}
	if (message!=WM_CTLCOLORDLG && message!=WM_CTLCOLORSTATIC &&
		message!=WM_CTLCOLOREDIT && message!=WM_CTLCOLORLISTBOX) return FALSE;
	auto canvas = reinterpret_cast<HDC>(key);
	bool input = message==WM_CTLCOLOREDIT || message==WM_CTLCOLORLISTBOX ||
		(message==WM_CTLCOLORSTATIC && GetDlgCtrlID(reinterpret_cast<HWND>(data))==IDC_OUTPUT);
	auto fill = input ? app.colors.surface : app.colors.bar;
	SetTextColor(canvas,app.colors.ink);
	SetBkColor(canvas,fill);
	SetDCBrushColor(canvas,fill);
	return reinterpret_cast<INT_PTR>(GetStockObject(DC_BRUSH));
}

inline int parse_Port(const wstring& value) {
	if (value.empty() || value.size()>5) return 0;
	int number = 0;
	for (wchar_t digit : value) {
		if (digit<L'0' || digit>L'9') return 0;
		number = number*10 + digit-L'0';
	}
	return number<=65535 ? number : 0;
}

// Фильтр применяется только к локальному снимку таблицы Windows.
using LocalPorts = std::bitset<65536>;
inline bool parse_Filter(const wstring& text,LocalPorts& filter) {
	LocalPorts selected;
	size_t start = 0;
	while (true) {
		auto end = text.find(L',',start);
		auto item = trim_Input(text.substr(start,end-start));
		auto dash = item.find(L'-');
		int first = parse_Port(trim_Input(item.substr(0,dash)));
		int last = dash==wstring::npos ? first : parse_Port(trim_Input(item.substr(dash+1)));
		if (!first || last<first) return false;
		for (int number=first; number<=last; ++number) selected.set(number);
		if (end==wstring::npos) break;
		start = end+1;
	}
	filter = selected;
	return true;
}

inline bool read_Listeners(ULONG family,LocalPorts& listening) {
	DWORD bytes = 0;
	std::vector<BYTE> storage;
	for (int attempt=0; attempt<4; ++attempt) {
		auto status = GetExtendedTcpTable(storage.empty()?nullptr:storage.data(),&bytes,FALSE,
			family,TCP_TABLE_OWNER_PID_LISTENER,0);
		if (status==ERROR_INSUFFICIENT_BUFFER) {
			storage.resize(bytes);
			continue;
		}
		if (status!=NO_ERROR || storage.empty()) return false;
		auto collect = [&](auto table) {
			for (DWORD index=0; index<table->dwNumEntries; ++index)
				listening.set(ntohs(static_cast<u_short>(table->table[index].dwLocalPort)));
		};
		if (family==AF_INET) collect(reinterpret_cast<MIB_TCPTABLE_OWNER_PID*>(storage.data()));
		else collect(reinterpret_cast<MIB_TCP6TABLE_OWNER_PID*>(storage.data()));
		return true;
	}
	return false;
}

inline wstring local_Report(const wstring& selection) {
	LocalPorts filter, listening;
	if (!parse_Filter(selection,filter)) return labels::invalidFilter;
	if (!read_Listeners(AF_INET,listening) || !read_Listeners(AF_INET6,listening)) return labels::localError;
	listening &= filter;
	wstring result = labels::localSummary + std::to_wstring(listening.count()) + L" / "
		+ std::to_wstring(filter.count()) + L"\r\n" + labels::localNote + L"\r\n\r\n";
	for (size_t port=1; port<listening.size(); ++port) {
		if (!listening.test(port)) continue;
		result += std::to_wstring(port);
		for (auto service : services)
			if (service.port==static_cast<int>(port)) result += wstring(L"\t")+service.name;
		result += L"\r\n";
	}
	return result;
}

inline INT_PTR CALLBACK local_Dialog(HWND dialog,UINT message,WPARAM key,LPARAM data) {
	if (auto brush=dialog_Color(dialog,message,key,data)) return brush;
	if (message==WM_INITDIALOG) {
		SendDlgItemMessageW(dialog,IDC_FILTER,EM_SETLIMITTEXT,1024,0);
		SendDlgItemMessageW(dialog,IDC_OUTPUT,EM_SETLIMITTEXT,1000000,0);
		key = IDC_PRESET;
	} else if (message!=WM_COMMAND) return FALSE;
	switch (LOWORD(key)) {
		case IDCANCEL:
			EndDialog(dialog,0);
			return TRUE;
		case IDC_PRESET:
			SetDlgItemTextW(dialog,IDC_FILTER,L"1-25565");
			[[fallthrough]];
		case IDOK:
			SetDlgItemTextW(dialog,IDC_OUTPUT,local_Report(read_Text(GetDlgItem(dialog,IDC_FILTER))).c_str());
			return TRUE;
	}
	return FALSE;
}

struct DirectRequest {
	wstring address;
	int port = 0;
	bool busy = false;
};

inline Service current_Service(HWND dialog) {
	auto row = SendDlgItemMessageW(dialog,IDC_PROTOCOL,CB_GETCURSEL,0,0);
	auto index = SendDlgItemMessageW(dialog,IDC_PROTOCOL,CB_GETITEMDATA,row,0);
	if (index<0 || static_cast<size_t>(index)>=std::size(services)) return {0,labels::tcpOnly};
	return services[index];
}

inline void update_Direct(HWND dialog) {
	auto service = current_Service(dialog);
	auto client = service.client;
	bool fixed = client==Client::ftp || client==Client::smb || client==Client::vnc;
	EnableWindow(GetDlgItem(dialog,IDC_PORT),!fixed);
	EnableWindow(GetDlgItem(dialog,IDC_USER_INPUT),uses_User(client) || client==Client::smb);
	EnableWindow(GetDlgItem(dialog,IDOK),client!=Client::none);
	SetDlgItemTextW(dialog,IDC_USER_INPUT,L"");
	SetDlgItemTextW(dialog,IDC_HELP_TEXT,client==Client::smb ? labels::smbHelp :
		client==Client::telnet ? labels::telnetHelp : fixed ? labels::presetHelp :
		client==Client::none ? labels::singleInfo : labels::clientHelp);
	if (service.port) SetDlgItemInt(dialog,IDC_PORT,service.port,FALSE);
}

// Windows показывает собственное окно авторизации. Пароль не проходит через приложение.
inline bool connect_Share(HWND dialog,const wstring& address,const wstring& user) {
	wstring target = L"\\\\" + address + L"\\IPC$";
	NETRESOURCEW resource{};
	resource.dwType = RESOURCETYPE_ANY;
	resource.lpRemoteName = target.data();
	DWORD status = WNetAddConnection3W(dialog,&resource,nullptr,user.empty()?nullptr:user.c_str(),
		CONNECT_INTERACTIVE|CONNECT_PROMPT|CONNECT_TEMPORARY);
	if (status==NO_ERROR) return true;
	if (status!=ERROR_CANCELLED)
		SetDlgItemTextW(dialog,IDC_HELP_TEXT,(labels::smbFailure+std::to_wstring(status)).c_str());
	return false;
}

inline INT_PTR CALLBACK direct_Dialog(HWND dialog,UINT message,WPARAM key,LPARAM data) {
	if (auto brush=dialog_Color(dialog,message,key,data)) return brush;
	if (message==WM_INITDIALOG) {
		SetWindowLongPtrW(dialog,DWLP_USER,data);
		auto& request = *reinterpret_cast<DirectRequest*>(data);
		SetDlgItemTextW(dialog,IDC_HOST_INPUT,request.address.c_str());
		SendDlgItemMessageW(dialog,IDC_HOST_INPUT,EM_SETLIMITTEXT,512,0);
		SendDlgItemMessageW(dialog,IDC_USER_INPUT,EM_SETLIMITTEXT,128,0);
		EnableWindow(GetDlgItem(dialog,IDC_SINGLE),!request.busy);
		auto combo = GetDlgItem(dialog,IDC_PROTOCOL);
		int selected = 0;
		for (size_t index=0; index<std::size(services); ++index) {
			auto service = services[index];
			if (service.client==Client::none) continue;
			auto row = SendMessageW(combo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(service.name));
			if (row<0) continue;
			SendMessageW(combo,CB_SETITEMDATA,row,index);
			if (service.client==Client::ssh) selected = static_cast<int>(row);
		}
		auto row = SendMessageW(combo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(labels::tcpOnly));
		SendMessageW(combo,CB_SETITEMDATA,row,std::size(services));
		SendMessageW(combo,CB_SETCURSEL,selected,0);
		update_Direct(dialog);
		return TRUE;
	}
	if (message!=WM_COMMAND) return FALSE;
	int action = LOWORD(key);
	if (action==IDCANCEL) {
		EndDialog(dialog,IDCANCEL);
		return TRUE;
	}
	if (action==IDC_PROTOCOL && HIWORD(key)==CBN_SELCHANGE) {
		update_Direct(dialog);
		return TRUE;
	}
	if (action!=IDOK && action!=IDC_SINGLE) return FALSE;
	auto& request = *reinterpret_cast<DirectRequest*>(GetWindowLongPtrW(dialog,DWLP_USER));
	auto service = current_Service(dialog);
	auto address = read_Text(GetDlgItem(dialog,IDC_HOST_INPUT));
	int port = parse_Port(read_Text(GetDlgItem(dialog,IDC_PORT)));
	auto user = read_Text(GetDlgItem(dialog,IDC_USER_INPUT));
	if (!valid_Host(address)) SetDlgItemTextW(dialog,IDC_HELP_TEXT,labels::invalid);
	else if (!port) SetDlgItemTextW(dialog,IDC_HELP_TEXT,labels::invalidPort);
	else if (action==IDC_SINGLE && !request.busy) {
		request.address = address;
		request.port = port;
		EndDialog(dialog,IDC_SINGLE);
	} else if (action==IDOK && service.client!=Client::none) {
		if (service.client==Client::smb) {
			if (!connect_Share(dialog,address,user)) return TRUE;
			user.clear();
		}
		if (!valid_User(user)) SetDlgItemTextW(dialog,IDC_HELP_TEXT,labels::badUser);
		else if (!launch_Client(dialog,service.client,address,user,port==service.port ? 0 : port))
			SetDlgItemTextW(dialog,IDC_HELP_TEXT,labels::launchError);
		else EndDialog(dialog,IDOK);
	}
	return TRUE;
}
