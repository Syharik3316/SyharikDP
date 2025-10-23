#define UNICODE
#define _WIN32_WINNT 0x0601

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <commctrl.h> // For Cue Banners
#include <VersionHelpers.h> // For OS Version
#include <commdlg.h> // For Save Dialog
#include <string>
#include <vector>
#include <map>
#include <sstream>
#include <thread>
#include <memory>
#include <array>
#include <algorithm>
#include <fstream> // For file writing

#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "advapi32.lib")

// --- Resource ID -- -
#define IDI_APPICON 101

// --- UI Element IDs ---
#define IDC_HOST_INPUT      102
#define IDC_SCAN_BUTTON     103
#define IDC_RESULT_LISTBOX  104
#define IDC_OS_LABEL        105
#define IDC_CONNECT_LISTBOX 106
#define IDC_CONNECT_BUTTON  107
#define IDC_USER_INPUT      108
#define IDC_LOCAL_OS_LABEL  109
#define IDC_PASSWORD_INPUT  110
#define IDC_INFO_BUTTON     111

// --- Custom Window Messages ---
#define WM_APP_ADD_LOG      (WM_APP + 1)
#define WM_APP_UPDATE_OS    (WM_APP + 2)
#define WM_APP_SCAN_COMPLETE (WM_APP + 3)
#define WM_APP_ADD_CONNECT_OPTION (WM_APP + 4)

// --- Global Handles & Data ---
HWND g_hMainWnd, g_hHostInput, g_hScanButton, g_hResultListbox, g_hOsLabel, g_hConnectListbox, g_hConnectButton, g_hUserInput, g_hPasswordInput, g_hLocalOsLabel, g_hInfoButton;
HFONT g_hFont;
std::thread g_scanThread;

// --- Helper function to convert string to wstring ---
std::wstring to_wstring(const std::string& str) {
    if (str.empty()) return std::wstring();
    int size_needed = MultiByteToWideChar(CP_UTF8, 0, &str[0], (int)str.size(), NULL, 0);
    std::wstring wstrTo(size_needed, 0);
    MultiByteToWideChar(CP_UTF8, 0, &str[0], (int)str.size(), &wstrTo[0], size_needed);
    return wstrTo;
}

std::string wstring_to_string(const std::wstring& wstr) {
    if (wstr.empty()) return std::string();
    int size_needed = WideCharToMultiByte(CP_UTF8, 0, &wstr[0], (int)wstr.size(), NULL, 0, NULL, NULL);
    std::string strTo(size_needed, 0);
    WideCharToMultiByte(CP_UTF8, 0, &wstr[0], (int)wstr.size(), &strTo[0], size_needed, NULL, NULL);
    return strTo;
}

// --- New Function: Get Local OS Info from Registry ---
std::wstring GetLocalOsInfo() {
    HKEY hKey;
    LONG lRes = RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", 0, KEY_READ, &hKey);
    if (lRes != ERROR_SUCCESS) {
        return L"Local OS: Unknown (Registry Read Failed)";
    }

    wchar_t buffer[256];
    DWORD dwBufferSize = sizeof(buffer);
    lRes = RegQueryValueExW(hKey, L"ProductName", NULL, NULL, (LPBYTE)buffer, &dwBufferSize);
    RegCloseKey(hKey);

    if (lRes == ERROR_SUCCESS) {
        return L"Local OS: " + std::wstring(buffer);
    } else {
        return L"Local OS: Unknown (Registry Query Failed)";
    }
}


// --- New Function: Save Log to File ---
void SaveLogToFile(HWND hwnd) {
    std::wstringstream log_content;
    int count = SendMessage(g_hResultListbox, LB_GETCOUNT, 0, 0);
    for (int i = 0; i < count; ++i) {
        int len = SendMessage(g_hResultListbox, LB_GETTEXTLEN, i, 0);
        std::vector<wchar_t> buffer(len + 1);
        SendMessage(g_hResultListbox, LB_GETTEXT, i, (LPARAM)buffer.data());
        log_content << buffer.data() << L"\r\n";
    }

    wchar_t filename[MAX_PATH] = { 0 };
    OPENFILENAMEW ofn = { 0 };
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hwnd;
    ofn.lpstrFile = filename;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrFilter = L"Text Files (*.txt)\0*.txt\0All Files (*.*)\0*.*\0";
    ofn.lpstrDefExt = L"txt";
    ofn.Flags = OFN_OVERWRITEPROMPT;

    if (GetSaveFileNameW(&ofn)) {
        std::wofstream file(filename);
        if (file.is_open()) {
            file << log_content.str();
        }
    }
}


// --- Port and Connection Info ---
struct PortInfo {
    std::string service_name;
    std::string connection_command_template;
};

const std::map<int, PortInfo> port_definitions = {
    {21,   {"FTP", "ftp {user}:{password}@{ip}"}},
    {22,   {"SSH", "ssh {user}@{ip}"}},
    {23,   {"Telnet", "telnet -l {user} {ip}"}},
    {80,   {"HTTP", "start http://{ip}"}},
    {443,  {"HTTPS", "start https://{ip}"}},
    {445,  {"SMB", "start \\\\{ip}\\"}},
    {3389, {"RDP", "start mstsc /v:{ip}"}},
    {5900, {"VNC", "start vncviewer {ip}"}},
    {8291, {"MikroTik WinBox", "start winbox64.exe {ip} {user} {password}"}},
    {25, {"SMTP", ""}}, {53, {"DNS", ""}}, {110, {"POP3", ""}}, {139, {"NetBIOS", ""}},
    {143, {"IMAP", ""}}, {5985, {"WinRM", ""}}
};
struct ScanThreadData { HWND hTargetWnd; std::wstring host; };
std::string exec(const char* cmd) { std::array<char, 256> buffer; std::string result; std::unique_ptr<FILE, decltype(&_pclose)> pipe(_popen(cmd, "r"), _pclose); if (!pipe) return ""; while (fgets(buffer.data(), buffer.size(), pipe.get()) != nullptr) { result += buffer.data(); } return result;}
std::string resolve_host_to_ip(const std::string& hostname) { if (inet_addr(hostname.c_str()) != INADDR_NONE) return hostname; hostent* host_entry = gethostbyname(hostname.c_str()); if (host_entry == nullptr) return ""; return std::string(inet_ntoa(*((in_addr*)host_entry->h_addr_list[0]))); }
int getTTL(const std::string& ip_address) { std::string command = "ping -n 1 -w 1000 " + ip_address; std::string result = exec(command.c_str()); size_t ttl_pos = result.find("TTL="); if (ttl_pos == std::string::npos) ttl_pos = result.find("ttl="); if (ttl_pos != std::string::npos) { ttl_pos += 4; size_t ttl_end_pos = result.find_first_not_of("0123456789", ttl_pos); try { return std::stoi(result.substr(ttl_pos, ttl_end_pos - ttl_pos)); } catch (...) { return 0; } } return 0; }
bool scanPort(const std::string& ip_address, int port) { SOCKET sock = socket(AF_INET, SOCK_STREAM, 0); if (sock == INVALID_SOCKET) return false; sockaddr_in server; server.sin_family = AF_INET; server.sin_port = htons(port); server.sin_addr.s_addr = inet_addr(ip_address.c_str()); u_long mode = 1; ioctlsocket(sock, FIONBIO, &mode); connect(sock, (struct sockaddr *)&server, sizeof(server)); fd_set fdset; FD_ZERO(&fdset); FD_SET(sock, &fdset); timeval timeout; timeout.tv_sec = 0; timeout.tv_usec = 500000; if (select(0, NULL, &fdset, NULL, &timeout) > 0) { int so_error; int len = sizeof(so_error); getsockopt(sock, SOL_SOCKET, SO_ERROR, (char*)&so_error, &len); closesocket(sock); return so_error == 0; } closesocket(sock); return false; }
void launchCommand(const std::string& command_str) { system(command_str.c_str()); }

// --- Background Scanning Thread ---
DWORD WINAPI ScanThreadFunc(LPVOID lpParam) {
    ScanThreadData* data = (ScanThreadData*)lpParam;
    std::string host_str = wstring_to_string(data->host);

    PostMessage(data->hTargetWnd, WM_APP_ADD_LOG, 0, (LPARAM)new std::wstring(L"Starting scan..."));

    std::string ip_address = resolve_host_to_ip(host_str);
    if (ip_address.empty()) {
        PostMessage(data->hTargetWnd, WM_APP_ADD_LOG, 0, (LPARAM)new std::wstring(L"Error: Failed to resolve host."));
        PostMessage(data->hTargetWnd, WM_APP_SCAN_COMPLETE, 0, 0);
        delete data; return 1;
    }
    
    std::wstringstream wss; wss << L"Host " << data->host.c_str() << L" resolved to IP: " << to_wstring(ip_address).c_str();
    PostMessage(data->hTargetWnd, WM_APP_ADD_LOG, 0, (LPARAM)new std::wstring(wss.str()));
    
    int ttl = getTTL(ip_address);
    std::string os_guess = "Unknown";
    if (ttl > 0) {
        if (ttl <= 64) os_guess = "Linux/Unix/RouterOS"; else if (ttl <= 128) os_guess = "Windows"; else os_guess = "Cisco";
    }
    
    std::map<int, PortInfo> open_ports;
    for (const auto& pair : port_definitions) {
        std::wstringstream log_msg;
        log_msg << L"Scanning port " << pair.first << L" (" << to_wstring(pair.second.service_name).c_str() << L")...";
        PostMessage(data->hTargetWnd, WM_APP_ADD_LOG, 0, (LPARAM)new std::wstring(log_msg.str()));
        if (scanPort(ip_address, pair.first)) {
            open_ports[pair.first] = pair.second;
            log_msg.str(L""); log_msg.clear();
            log_msg << L"-> Port " << pair.first << L" - OPEN!";
            PostMessage(data->hTargetWnd, WM_APP_ADD_LOG, 0, (LPARAM)new std::wstring(log_msg.str()));
        }
    }
    
    if (os_guess == "Windows" && (open_ports.count(5985) > 0)) os_guess = "Windows Server (WinRM)";
    
    std::wstringstream os_msg; os_msg << L"Guessed OS (TTL=" << ttl << L"): " << to_wstring(os_guess).c_str();
    PostMessage(data->hTargetWnd, WM_APP_UPDATE_OS, 0, (LPARAM)new std::wstring(os_msg.str()));

    for (const auto& pair : open_ports) {
        if (!pair.second.connection_command_template.empty()) {
            std::wstringstream connect_msg; connect_msg << to_wstring(pair.second.service_name).c_str() << L" (" << pair.first << L")";
            PostMessage(data->hTargetWnd, WM_APP_ADD_CONNECT_OPTION, (WPARAM)new std::string(pair.second.connection_command_template), (LPARAM)new std::wstring(connect_msg.str()));
        }
    }

    PostMessage(data->hTargetWnd, WM_APP_SCAN_COMPLETE, 0, 0);
    delete data; return 0;
}

// --- UI Control Creation Helper ---
void SetAppFont(HWND hwnd) { SendMessage(hwnd, WM_SETFONT, (WPARAM)g_hFont, TRUE); }

// --- Window Procedure ---
LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE: {
            g_hFont = (HFONT)GetStockObject(DEFAULT_GUI_FONT);

            g_hHostInput = CreateWindowW(L"EDIT", L"", WS_VISIBLE | WS_CHILD | WS_BORDER | ES_AUTOHSCROLL, 10, 10, 280, 25, hwnd, (HMENU)IDC_HOST_INPUT, NULL, NULL);
            SendMessage(g_hHostInput, EM_SETCUEBANNER, FALSE, (LPARAM)L"Enter host or IP address");

            g_hScanButton = CreateWindowW(L"BUTTON", L"Scan", WS_VISIBLE | WS_CHILD, 300, 10, 120, 25, hwnd, (HMENU)IDC_SCAN_BUTTON, NULL, NULL);
            
            g_hLocalOsLabel = CreateWindowW(L"STATIC", GetLocalOsInfo().c_str(), WS_VISIBLE | WS_CHILD, 10, 40, 410, 20, hwnd, (HMENU)IDC_LOCAL_OS_LABEL, NULL, NULL);
            g_hOsLabel = CreateWindowW(L"STATIC", L"Guessed OS: Waiting", WS_VISIBLE | WS_CHILD, 10, 60, 410, 20, hwnd, (HMENU)IDC_OS_LABEL, NULL, NULL);
            
            g_hResultListbox = CreateWindowW(L"LISTBOX", L"", WS_VISIBLE | WS_CHILD | WS_BORDER | LBS_HASSTRINGS | WS_VSCROLL, 10, 85, 410, 150, hwnd, (HMENU)IDC_RESULT_LISTBOX, NULL, NULL);
            
            g_hConnectListbox = CreateWindowW(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VISIBLE | WS_CHILD, 10, 240, 180, 100, hwnd, (HMENU)IDC_CONNECT_LISTBOX, NULL, NULL);
            g_hUserInput = CreateWindowW(L"EDIT", L"", WS_VISIBLE | WS_CHILD | WS_BORDER, 200, 240, 100, 25, hwnd, (HMENU)IDC_USER_INPUT, NULL, NULL);
            SendMessage(g_hUserInput, EM_SETCUEBANNER, FALSE, (LPARAM)L"User");
            g_hPasswordInput = CreateWindowW(L"EDIT", L"", WS_VISIBLE | WS_CHILD | WS_BORDER | ES_PASSWORD, 310, 240, 100, 25, hwnd, (HMENU)IDC_PASSWORD_INPUT, NULL, NULL);
            SendMessage(g_hPasswordInput, EM_SETCUEBANNER, FALSE, (LPARAM)L"Password");
            g_hConnectButton = CreateWindowW(L"BUTTON", L"Connect", WS_VISIBLE | WS_CHILD | WS_DISABLED, 420, 240, 110, 25, hwnd, (HMENU)IDC_CONNECT_BUTTON, NULL, NULL);

            g_hInfoButton = CreateWindowW(L"BUTTON", L"Info", WS_VISIBLE | WS_CHILD, 10, 270, 80, 25, hwnd, (HMENU)IDC_INFO_BUTTON, NULL, NULL);


            SetAppFont(g_hHostInput); SetAppFont(g_hScanButton); SetAppFont(g_hLocalOsLabel); SetAppFont(g_hOsLabel); SetAppFont(g_hResultListbox); SetAppFont(g_hConnectListbox); SetAppFont(g_hUserInput); SetAppFont(g_hPasswordInput); SetAppFont(g_hConnectButton); SetAppFont(g_hInfoButton);
            break;
        }
        case WM_SIZE: { // Handle window resizing
            UINT width = LOWORD(lParam);
            UINT height = HIWORD(lParam);
            
            // --- Dynamic layout constants ---
            const int margin = 10;
            const int button_width = 110;
            const int combo_width = 180;
            const int user_input_width = 100;
            const int password_input_width = 100;
            const int input_height = 25;
            const int label_height = 20;

            MoveWindow(g_hHostInput, margin, margin, width - margin * 2 - button_width - margin, input_height, TRUE);
            MoveWindow(g_hScanButton, width - button_width - margin, margin, button_width, input_height, TRUE);
            MoveWindow(g_hLocalOsLabel, margin, margin + input_height + 5, width - margin * 2, label_height, TRUE);
            MoveWindow(g_hOsLabel, margin, margin + input_height + 5 + label_height, width - margin * 2, label_height, TRUE);
            
            MoveWindow(g_hConnectListbox, margin, height - input_height - margin - 35, combo_width, input_height, TRUE);
            MoveWindow(g_hUserInput, margin + combo_width + margin, height - input_height - margin - 35, user_input_width, input_height, TRUE);
            MoveWindow(g_hPasswordInput, margin + combo_width + margin + user_input_width + margin, height - input_height - margin - 35, password_input_width, input_height, TRUE);
            MoveWindow(g_hConnectButton, margin + combo_width + margin + user_input_width + margin + password_input_width + margin, height - input_height - margin - 35, button_width, input_height, TRUE);
            
            MoveWindow(g_hInfoButton, margin, height - input_height - margin, button_width, input_height, TRUE);

            MoveWindow(g_hResultListbox, margin, margin + input_height + 5 + label_height * 2 + 5, width - margin * 2, height - (margin + input_height + 5 + label_height * 2 + 5) - input_height - margin - margin - 35, TRUE);

            break;
        }
        case WM_COMMAND: {
            switch (LOWORD(wParam)) {
                case IDC_SCAN_BUTTON: {
                    EnableWindow(g_hScanButton, FALSE); EnableWindow(g_hConnectButton, FALSE);
                    SendMessage(g_hResultListbox, LB_RESETCONTENT, 0, 0); SendMessage(g_hConnectListbox, CB_RESETCONTENT, 0, 0);
                    SetWindowTextW(g_hOsLabel, L"Guessed OS: Scanning...");
                    int len = GetWindowTextLengthW(g_hHostInput) + 1; std::wstring host(len, L'\0');
                    GetWindowTextW(g_hHostInput, &host[0], len); host.resize(wcslen(&host[0]));
                    if(g_scanThread.joinable()) g_scanThread.join();
                    g_scanThread = std::thread(ScanThreadFunc, new ScanThreadData{hwnd, host});
                    g_scanThread.detach();
                    break;
                }
                case IDC_CONNECT_BUTTON: {
                    int idx = SendMessage(g_hConnectListbox, CB_GETCURSEL, 0, 0);
                    if (idx != CB_ERR) {
                        std::string* cmd_template = (std::string*)SendMessage(g_hConnectListbox, CB_GETITEMDATA, idx, 0);
                        if(cmd_template) {
                            int host_len = GetWindowTextLengthW(g_hHostInput) + 1; std::wstring whost(host_len, L'\0');
                            GetWindowTextW(g_hHostInput, &whost[0], host_len); whost.resize(wcslen(&whost[0]));
                            std::string host_str = wstring_to_string(whost);
                            std::string ip = resolve_host_to_ip(host_str);

                            int user_len = GetWindowTextLengthW(g_hUserInput) + 1; std::wstring wuser(user_len, L'\0');
                            GetWindowTextW(g_hUserInput, &wuser[0], user_len); wuser.resize(wcslen(&wuser[0]));
                            std::string user = wstring_to_string(wuser);
                            
                            int password_len = GetWindowTextLengthW(g_hPasswordInput) + 1; std::wstring wpassword(password_len, L'\0');
                            GetWindowTextW(g_hPasswordInput, &wpassword[0], password_len); wpassword.resize(wcslen(&wpassword[0]));
                            std::string password = wstring_to_string(wpassword);

                            std::string final_cmd = *cmd_template;
                            size_t ip_pos = final_cmd.find("{ip}");
                            if (ip_pos != std::string::npos) final_cmd.replace(ip_pos, 4, ip);
                            size_t user_pos = final_cmd.find("{user}");
                            if (user_pos != std::string::npos) final_cmd.replace(user_pos, 6, user);
                            size_t password_pos = final_cmd.find("{password}");
                            if (password_pos != std::string::npos) final_cmd.replace(password_pos, 10, password);

                            launchCommand(final_cmd);
                        }
                    }
                    break;
                }
                 case IDC_INFO_BUTTON: {
                    MessageBoxW(hwnd, L"SyharikDP v2.0\n\nDeveloped by syharik3316", L"About", MB_OK | MB_ICONINFORMATION);
                    break;
                }
            }
            break;
        }
        case WM_APP_ADD_LOG: { SendMessage(g_hResultListbox, LB_ADDSTRING, 0, (LPARAM)((std::wstring*)lParam)->c_str()); delete (std::wstring*)lParam; break; }
        case WM_APP_UPDATE_OS: { SetWindowTextW(g_hOsLabel, ((std::wstring*)lParam)->c_str()); delete (std::wstring*)lParam; break; }
        case WM_APP_ADD_CONNECT_OPTION: {
            std::wstring* conn_msg = (std::wstring*)lParam;
            int idx = SendMessage(g_hConnectListbox, CB_ADDSTRING, 0, (LPARAM)conn_msg->c_str());
            SendMessage(g_hConnectListbox, CB_SETITEMDATA, idx, (LPARAM)wParam);
            SendMessage(g_hConnectListbox, CB_SETCURSEL, 0, 0);
            delete conn_msg;
            break;
        }
        case WM_APP_SCAN_COMPLETE: {
            EnableWindow(g_hScanButton, TRUE);
            if (SendMessage(g_hConnectListbox, CB_GETCOUNT, 0, 0) > 0) EnableWindow(g_hConnectButton, TRUE);
            PostMessage(g_hMainWnd, WM_APP_ADD_LOG, 0, (LPARAM)new std::wstring(L"Scan complete."));
            if (MessageBoxW(hwnd, L"Scan is complete. Do you want to save the log?", L"Save Log", MB_YESNO | MB_ICONQUESTION) == IDYES) {
                SaveLogToFile(hwnd);
            }
            break;
        }
        case WM_DESTROY: { 
            DeleteObject(g_hFont);
            PostQuitMessage(0); 
            break; 
        }
        default: return DefWindowProc(hwnd, msg, wParam, lParam);
    }
    return 0;
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR, int nCmdShow) {
    WSADATA wsaData; if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) return 1;
    const wchar_t CLASS_NAME[] = L"SyharikDPWindowClass";
    WNDCLASSEXW wc = {};
    wc.cbSize        = sizeof(WNDCLASSEXW);
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = hInstance;
    wc.lpszClassName = CLASS_NAME;
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.hCursor       = LoadCursor(NULL, IDC_ARROW);
    wc.hIcon         = LoadIcon(hInstance, MAKEINTRESOURCE(IDI_APPICON));
    wc.hIconSm       = LoadIcon(hInstance, MAKEINTRESOURCE(IDI_APPICON));
    RegisterClassExW(&wc);

    g_hMainWnd = CreateWindowExW(0, CLASS_NAME, L"SyharikDP V2.0", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 600, 450, NULL, NULL, hInstance, NULL);
    
    if (g_hMainWnd == NULL) return 0;
    ShowWindow(g_hMainWnd, nCmdShow);
    UpdateWindow(g_hMainWnd);
    MSG msg = {};
    while (GetMessage(&msg, NULL, 0, 0)) { TranslateMessage(&msg); DispatchMessage(&msg); }
    WSACleanup(); return 0;
}
