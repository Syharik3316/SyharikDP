#define SYHARIK_TEST
#include "main.cc"
#include <cassert>
#include <iostream>

void test_Input() {
	assert(trim_Input(L" \t host.example \r\n")==L"host.example");
	assert(trim_Input(L" \t").empty());
	for (auto value : {L"127.0.0.1",L"host-1.example",L"localhost"}) assert(valid_Host(value));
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
	DestroyWindow(window);
	app.release();
}

int main() {
	WSADATA network{};
	assert(WSAStartup(MAKEWORD(2,2),&network)==0);
	test_Input();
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
	session.results = {{services[0],false},{services[1],true}};
	test_Report(session);
	test_Window(session);
	WSACleanup();
	std::cout << "OK\n";
}
