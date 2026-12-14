#define SYHARIK_TEST
#include "main.cc"
#include <cassert>
#include <iostream>

void test_Input() {
	assert(trim_Input(L" \t host.example \r\n")==L"host.example");
	assert(trim_Input(L" \t").empty());
	for (auto value : {L"127.0.0.1",L"host-1.example",L"localhost",L"91.204.74.19",L"syharik.ru"}) assert(valid_Host(value));
	for (auto value : {L"",L"example..org",L"256.0.0.1",L"host:80",L"http://host",L"-a",L"a-",L"host name",L"host&other"})
		assert(!valid_Host(value));
	assert(!valid_Host(wstring(64,L'a')+L".org"));
	assert(valid_User(L"") && valid_User(L"test.name-1"));
	assert(!valid_User(L"-option") && !valid_User(L"name&other"));
}

void test_Report(const Session& session) {
	assert(session.count_Open()==1);
	auto report = session.get_Report();
	assert(report.find(labels::done)!=wstring::npos);
	assert(report.find(labels::missing)!=wstring::npos);
	assert(report.find(labels::open)!=wstring::npos);
	auto path = directory / "test-report.txt";
	assert(write_Report(path,report));
	std::ifstream input(path,std::ios::binary);
	std::string bytes((std::istreambuf_iterator<char>(input)),{});
	input.close();
	assert(bytes.substr(0,3)=="\xEF\xBB\xBF");
	assert(bytes.find("\r\r\n")==std::string::npos);
	wstring decoded(report.size(),0);
	assert(MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,bytes.data()+3,bytes.size()-3,decoded.data(),decoded.size())>0);
	assert(decoded==report);
	files::remove(path);
	assert(!write_Report(directory,report));
}

// Проверка состояний окна без открытия сетевых подключений и внешних клиентов.
void test_Window(const Session& session) {
	WNDCLASSW type{};
	type.lpszClassName = L"SyharikTest";
	type.lpfnWndProc = handle_Window;
	type.hInstance = GetModuleHandleW(nullptr);
	assert(RegisterClassW(&type));
	HWND window = CreateWindowW(type.lpszClassName,L"",WS_OVERLAPPEDWINDOW,0,0,850,772,nullptr,nullptr,type.hInstance,nullptr);
	assert(window);
	assert(!IsWindowEnabled(app.save) && !IsWindowEnabled(app.connect));
	SetWindowTextW(app.host,session.host.c_str());
	app.session = session;
	refresh_Clients();
	assert(IsWindowEnabled(app.save) && IsWindowEnabled(app.connect));
	assert(selected_Client()==Client::ssh && IsWindowEnabled(app.username));
	SetWindowTextW(app.host,L"changed.example");
	assert(!IsWindowEnabled(app.connect));
	SetWindowTextW(app.host,session.host.c_str());
	assert(IsWindowEnabled(app.connect));
	app.session.phase = Phase::stopped;
	refresh_Clients();
	assert(!IsWindowEnabled(app.connect) && IsWindowEnabled(app.copy));
	app.session.phase = Phase::error;
	app.session.error = labels::unresolved;
	refresh_Clients();
	assert(!IsWindowEnabled(app.connect));
	assert(app.session.get_Report().find(labels::unresolved)!=wstring::npos);
	for (int iteration=0; iteration<100; ++iteration) {
		app.session = session;
		refresh_Clients();
		assert(SendMessageW(app.clients,CB_GETCOUNT,0,0)==1);
	}
	app.session.results.clear();
	for (auto service : services) app.session.results.push_back({service,Outcome::accepted});
	refresh_Clients();
	app.refresh_Rows();
	assert(app.session.uncertain() && !IsWindowEnabled(app.connect));
	assert(app.session.get_Report().find(labels::explanation)!=wstring::npos);
	assert(app.session.get_Report().find(L"\tОткрыт\t")==wstring::npos);
	assert(SendMessageW(app.list,LB_GETCOUNT,0,0)==15);
	assert(GetMenuItemCount(GetMenu(window))==3);
	for (int mode : {IDM_LIGHT,IDM_DARK,IDM_SYSTEM}) {
		app.preferences.mode = mode;
		app.apply_Theme();
		SendMessageW(window,WM_SETTINGCHANGE,0,0);
		assert(app.colors.surface == (app.preferences.dark() ? night.surface : day.surface));
		auto themes = GetSubMenu(GetSubMenu(GetMenu(window),1),0);
		assert(GetMenuState(themes,mode,MF_BYCOMMAND) & MF_CHECKED);
	}
	DestroyWindow(window);
	app.release();
}

// Сокеты принадлежат тесту. Второй порт занят, но не принимает соединений.
void test_Loopback() {
	for (bool listening : {true,false}) {
		SOCKET endpoint = socket(AF_INET,SOCK_STREAM,0);
		assert(endpoint != INVALID_SOCKET);
		sockaddr_in local{};
		local.sin_family = AF_INET;
		local.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
		assert(bind(endpoint,reinterpret_cast<sockaddr*>(&local),sizeof(local)) == 0);
		int size = sizeof(local);
		assert(getsockname(endpoint,reinterpret_cast<sockaddr*>(&local),&size) == 0);
		if (listening) assert(listen(endpoint,1) == 0);
		auto result = scan_Port("127.0.0.1",ntohs(local.sin_port));
		assert(closesocket(endpoint) == 0);
		std::cout << "listening=" << listening << " accepted=" << (result==Outcome::accepted) << std::endl;
		if (listening) assert(result==Outcome::accepted);
		else assert(result==Outcome::refused || result==Outcome::timeout);
	}
}

int main() {
	WSADATA network{};
	assert(WSAStartup(MAKEWORD(2,2),&network)==0);
	test_Input();
	LocalPorts filter;
	assert(parse_Filter(L"22,80,100-150,110,65535",filter));
	assert(filter.count()==54 && filter[22] && filter[150] && !filter[151]);
	assert(parse_Filter(L"1-25565",filter) && filter.count()==25565);
	for (auto bad : {L"",L"0",L"65536",L"1-",L"80,",L"4-1",L"1--2",L"1.0"})
		assert(!parse_Filter(bad,filter));
	Session single;
	single.singlePort = 25565;
	assert(single.total()==1 && single.service_At(0).port==25565);
	single.results.push_back({single.service_At(0),Outcome::accepted});
	assert(!single.uncertain() && single.count_Open()==1);
	assert(single.get_Report().find(labels::singleInfo)!=wstring::npos);
	DirectRequest request{L"localhost",0,false};
	HWND dialog = CreateDialogParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(IDD_DIRECT),nullptr,
		direct_Dialog,reinterpret_cast<LPARAM>(&request));
	assert(dialog && current_Service(dialog).client==Client::ssh);
	assert(GetDlgItemInt(dialog,IDC_PORT,nullptr,FALSE)==22);
	assert(read_Text(GetDlgItem(dialog,IDC_HOST_INPUT))==L"localhost");
	SetDlgItemTextW(dialog,IDC_PORT,L"65536");
	SendMessageW(dialog,WM_COMMAND,IDC_SINGLE,0);
	assert(read_Text(GetDlgItem(dialog,IDC_HELP_TEXT))==labels::invalidPort);
	DestroyWindow(dialog);
	HWND local = CreateDialogW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(IDD_LOCAL),nullptr,local_Dialog);
	assert(local && read_Text(GetDlgItem(local,IDC_OUTPUT)).find(labels::localSummary)==0);
	DestroyWindow(local);
	test_Loopback();
	Preferences settings;
	assert(settings.uses_Dark(true) && !settings.uses_Dark(false));
	settings.mode = IDM_LIGHT;
	assert(!settings.uses_Dark(true));
	settings.mode = IDM_DARK;
	settings.compact = true;
	Preferences saved;
	saved.decode(settings.encode());
	assert(saved.compact && saved.uses_Dark(false));
	assert(classify_Error(WSAECONNREFUSED)==Outcome::refused);
	assert(classify_Error(WSAETIMEDOUT)==Outcome::timeout);
	assert(classify_Error(WSAENETUNREACH)==Outcome::failure);
	{
		std::ofstream settings(directory / "debug-test.env",std::ios::binary);
		settings << "\xEF\xBB\xBF" "DEBUG=1\r\n";
	}
	load_Debug(directory / "debug-test.env");
	assert(debugEnabled);
	files::remove(directory / "debug-test.env");
	Session session;
	session.host = L"test.example";
	session.address = L"127.0.0.1";
	session.phase = Phase::complete;
	session.results = {{services[0],Outcome::timeout},{services[1],Outcome::accepted}};
	test_Report(session);
	test_Window(session);
	WSACleanup();
	std::cout << "OK\n";
}
