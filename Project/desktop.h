#pragma once
#include <shellapi.h>
#include <commdlg.h>

files::path get_Directory() {
	wchar_t path[32768]{};
	GetModuleFileNameW(nullptr, path, std::size(path));
	return files::path(path).parent_path();
}

const auto directory = get_Directory();
bool debugEnabled = false;

void load_Debug(const files::path& path = directory / ".env") {
	std::ifstream settings(path);
	std::string line;
	while (std::getline(settings, line)) {
		if (line.rfind("\xEF\xBB\xBF", 0) == 0) line.erase(0, 3);
		if (line == "DEBUG=1") debugEnabled = true;
		if (line == "DEBUG=0") debugEnabled = false;
	}
}

void debug_Event(const wchar_t* event) {
	if (debugEnabled) OutputDebugStringW(event);
}

wstring read_Text(HWND field) {
	wstring value(GetWindowTextLengthW(field) + 1, 0);
	int length = GetWindowTextW(field, value.data(), static_cast<int>(value.size()));
	value.resize(length);
	return trim_Input(value);
}

wstring get_LocalSystem() {
	wchar_t product[256]{};
	DWORD size = sizeof(product);
	const wchar_t* key = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion";
	if (RegGetValueW(HKEY_LOCAL_MACHINE, key, L"ProductName", RRF_RT_REG_SZ, nullptr, product, &size) != ERROR_SUCCESS)
		return labels::local + wstring(labels::unknown);
	wstring name = product;
	wchar_t build[32]{};
	size = sizeof(build);
	if (RegGetValueW(HKEY_LOCAL_MACHINE, key, L"CurrentBuildNumber", RRF_RT_REG_SZ, nullptr, build, &size) == ERROR_SUCCESS
		&& _wtoi(build) >= 22000 && name.find(L"Windows 10") == 0) name.replace(8, 2, L"11");
	return labels::local + name;
}

bool copy_Report(HWND window, const wstring& report) {
	size_t bytes = (report.size() + 1) * sizeof(wchar_t);
	HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes);
	if (!memory) return false;
	void* buffer = GlobalLock(memory);
	if (!buffer) {
		GlobalFree(memory);
		return false;
	}
	memcpy(buffer, report.c_str(), bytes);
	GlobalUnlock(memory);
	bool success = false;
	if (OpenClipboard(window)) {
		success = EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, memory);
		CloseClipboard();
	}
	if (!success) GlobalFree(memory);
	return success;
}

bool write_Report(const files::path& path, const wstring& report) {
	int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, report.data(), static_cast<int>(report.size()), nullptr, 0, nullptr, nullptr);
	if (size <= 0) return false;
	std::string utf8(size, 0);
	if (!WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, report.data(), static_cast<int>(report.size()), utf8.data(), size, nullptr, nullptr)) return false;
	std::ofstream output(path, std::ios::binary);
	output << "\xEF\xBB\xBF" << utf8;
	output.close();
	return output.good();
}

const wchar_t* save_Report(HWND window, const wstring& report) {
	wchar_t filename[32768] = L"SyharikDP.txt";
	OPENFILENAMEW dialog{};
	dialog.lStructSize = sizeof(dialog);
	dialog.hwndOwner = window;
	dialog.lpstrFile = filename;
	dialog.nMaxFile = std::size(filename);
	dialog.lpstrFilter = labels::fileFilter;
	dialog.lpstrDefExt = L"txt";
	dialog.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
	if (!GetSaveFileNameW(&dialog)) return CommDlgExtendedError() ? labels::saveError : L"";
	return write_Report(filename, report) ? labels::saved : labels::saveError;
}

bool uses_User(Client client) {
	return client == Client::ssh || client == Client::telnet || client == Client::winbox;
}

// Адрес и имя проверяются до запуска. Пароль получает только клиент или Windows.
bool launch_Client(HWND window, Client client, const wstring& address, const wstring& user, int port=0) {
	if (!valid_Host(address) || !valid_User(user) || port<0 || port>65535) return false;
	wstring suffix = port ? L":" + std::to_wstring(port) : L"";
	wchar_t systemPath[MAX_PATH]{};
	if (!GetSystemDirectoryW(systemPath, MAX_PATH)) return false;
	files::path systemDir(systemPath);
	wstring target, arguments = address;
	switch (client) {
		case Client::web: case Client::secureWeb: case Client::smb:
			target = client == Client::smb ? L"\\\\" + address + L"\\" :
				(client == Client::web ? L"http://" : L"https://") + address + suffix + L"/";
			arguments.clear();
			break;
		case Client::ftp: target = systemDir / L"ftp.exe"; break;
		case Client::telnet:
			target = systemDir / L"telnet.exe";
			if (!user.empty()) arguments = L"-l " + user + L" " + address;
			if (port) arguments += L" " + std::to_wstring(port);
			break;
		case Client::ssh:
			target = systemDir / L"OpenSSH" / L"ssh.exe";
			if (!user.empty()) arguments = user + L"@" + address;
			if (port) arguments = L"-p " + std::to_wstring(port) + L" " + arguments;
			break;
		case Client::rdp:
			target = systemDir / L"mstsc.exe";
			arguments = L"/v:" + address + suffix;
			break;
		case Client::winbox:
			target = directory / L"winbox64.exe";
			arguments += suffix;
			if (!user.empty()) arguments += L" " + user;
			break;
		case Client::vnc: {
			wchar_t viewer[32768]{};
			DWORD size = sizeof(viewer);
			if (RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\App Paths\\vncviewer.exe",
				nullptr, RRF_RT_REG_SZ, nullptr, viewer, &size) == ERROR_SUCCESS && files::path(viewer).is_absolute())
				target = viewer;
			else target = directory / L"vncviewer.exe";
			break;
		}
		default: return false;
	}
	SHELLEXECUTEINFOW launch{};
	launch.cbSize = sizeof(launch);
	launch.hwnd = window;
	launch.fMask = SEE_MASK_FLAG_NO_UI | SEE_MASK_ASYNCOK;
	launch.lpFile = target.c_str();
	launch.lpParameters = arguments.empty() ? nullptr : arguments.c_str();
	launch.nShow = SW_SHOWNORMAL;
	return ShellExecuteExW(&launch);
}
