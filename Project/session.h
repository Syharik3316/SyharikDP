#pragma once
#include "text.h"
#include <atomic>
#include <mutex>
#include <string>
#include <vector>
#include <thread>
#include <algorithm>
#include <fstream>
#include <filesystem>

using std::wstring;
namespace files = std::filesystem;
enum class Client { none, ftp, ssh, telnet, web, secureWeb, smb, rdp, vnc, winbox };
struct Service {
	int port;
	const wchar_t* name;
	Client client = Client::none;
};

constexpr Service services[] = {
	{21,L"FTP",Client::ftp}, {22,L"SSH",Client::ssh}, {23,L"Telnet",Client::telnet},
	{25,L"SMTP"}, {53,L"DNS"}, {80,L"HTTP",Client::web}, {110,L"POP3"},
	{139,L"NetBIOS"}, {143,L"IMAP"}, {443,L"HTTPS",Client::secureWeb},
	{445,L"SMB",Client::smb}, {3389,L"RDP",Client::rdp}, {5900,L"VNC",Client::vnc},
	{5985,L"WinRM"}, {8291,L"MikroTik WinBox",Client::winbox}
};

enum class Phase { idle, running, stopped, error, complete };
struct Result {
	Service service;
	bool open;
};
struct Session {
	Phase phase = Phase::idle;
	wstring host, address, system, error;
	int ttl = 0;
	std::vector<Result> results;

	int count_Open() const {
		return std::count_if(results.begin(), results.end(), [](const Result& row){ return row.open; });
	}

	const wchar_t* get_Status() const {
		switch (phase) {
			case Phase::running: return labels::working;
			case Phase::stopped: return labels::cancelled;
			case Phase::complete: return labels::done;
			case Phase::error: return labels::failed;
			default: return labels::ready;
		}
	}

	wstring get_Summary() const {
		return labels::checked + std::to_wstring(results.size()) + L" / " + std::to_wstring(std::size(services))
			+ L"      " + labels::opened + std::to_wstring(count_Open());
	}

	wstring get_System() const {
		return labels::os + (system.empty() ? wstring(labels::unknown) : system)
			+ (ttl ? L"  (TTL " + std::to_wstring(ttl) + L")" : L"");
	}

	wstring get_Report() const {
		wstring report = wstring(labels::title) + L"  |  " + get_Status() + L"\r\n" + host + L"  " + address
			+ L"\r\n" + get_System() + L"\r\n" + get_Summary() + L"\r\n";
		if (!error.empty()) report += error + L"\r\n";
		report += wstring(L"\r\n") + labels::port + L"\t" + labels::service + L"\t" + labels::status + L"\r\n";
		for (const auto& row : results) {
			report += std::to_wstring(row.service.port) + L"\t" + row.service.name + L"\t"
				+ (row.open ? labels::open : labels::missing) + L"\r\n";
		}
		return report;
	}
};

inline wstring trim_Input(const wstring& value) {
	const auto first = value.find_first_not_of(L" \t\r\n");
	if (first == wstring::npos) return {};
	return value.substr(first, value.find_last_not_of(L" \t\r\n") - first + 1);
}

inline bool is_LetterOrDigit(wchar_t symbol) {
	return (symbol >= L'a' && symbol <= L'z') || (symbol >= L'A' && symbol <= L'Z')
		|| (symbol >= L'0' && symbol <= L'9');
}

inline bool valid_Host(const wstring& host) {
	if (host.empty() || host.size() > 253) return false;
	if (host.find_first_not_of(L"0123456789.") == wstring::npos) {
		IN_ADDR address{};
		return InetPtonW(AF_INET, host.c_str(), &address) == 1;
	}
	size_t length = 0;
	wchar_t previous = 0;
	for (auto symbol : host) {
		if (symbol == L'.') {
			if (!length || previous == L'-') return false;
			length = 0;
		} else {
			if (!is_LetterOrDigit(symbol) && !(symbol == L'-' && length)) return false;
			if (++length > 63) return false;
		}
		previous = symbol;
	}
	return length && previous != L'-';
}

inline bool valid_User(const wstring& user) {
	return user.empty() || (user.front() != L'-' && std::all_of(user.begin(), user.end(), [](wchar_t symbol){
		return is_LetterOrDigit(symbol) || symbol == L'_' || symbol == L'.' || symbol == L'-';
	}));
}

// Рабочий поток публикует только копии. Окно забирает снимок по таймеру.
struct Worker {
	std::mutex guard;
	Session latest;
	std::atomic_bool cancelled{false};
	std::thread thread;

	void publish(const Session& session) {
		std::lock_guard<std::mutex> lock(guard);
		latest = session;
	}

	Session read() {
		std::lock_guard<std::mutex> lock(guard);
		return latest;
	}

	~Worker() {
		cancelled = true;
		if (thread.joinable()) thread.join();
	}
};
