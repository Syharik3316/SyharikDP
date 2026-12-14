#pragma once
#include "resource.h"
#include <dwmapi.h>

struct Palette {
	COLORREF surface, bar, ink, muted, line, edge, accent, selected, good, danger, actionText;
};
constexpr Palette day = {
	RGB(255,255,255),RGB(244,245,247),RGB(26,31,37),RGB(76,85,94),RGB(221,225,230),
	RGB(146,153,161),RGB(0,98,165),RGB(222,239,252),RGB(0,104,68),RGB(160,55,17),RGB(255,255,255)
};
constexpr Palette night = {
	RGB(31,32,35),RGB(42,43,47),RGB(241,243,245),RGB(191,197,205),RGB(64,67,72),
	RGB(116,122,131),RGB(124,198,251),RGB(42,70,94),RGB(107,219,168),RGB(255,181,125),RGB(13,28,40)
};

struct Preferences {
	static constexpr auto key = L"Software\\SyharikDP";
	int mode = IDM_SYSTEM;
	bool compact = false;

	void decode(DWORD value) {
		mode = IDM_SYSTEM + ((value & 3) <= 2 ? value & 3 : 0);
		compact = (value & 4) != 0;
	}

	DWORD encode() const { return (mode-IDM_SYSTEM) | (compact ? 4 : 0); }

	void load() {
		DWORD value = 0, bytes = sizeof(value);
		if (RegGetValueW(HKEY_CURRENT_USER,key,L"View",RRF_RT_REG_DWORD,nullptr,&value,&bytes)==ERROR_SUCCESS)
			decode(value);
	}

	bool save() const {
		DWORD value = encode();
		return RegSetKeyValueW(HKEY_CURRENT_USER,key,L"View",REG_DWORD,&value,sizeof(value))==ERROR_SUCCESS;
	}

	bool uses_Dark(bool systemDark) const {
		return mode==IDM_DARK || (mode==IDM_SYSTEM && systemDark);
	}

	bool dark() const {
		DWORD light = 1, bytes = sizeof(light);
		const wchar_t* personalize = L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize";
		bool available = RegGetValueW(HKEY_CURRENT_USER,personalize,L"AppsUseLightTheme",RRF_RT_REG_DWORD,
			nullptr,&light,&bytes)==ERROR_SUCCESS;
		return uses_Dark(available && !light);
	}

	void install_Menu(HWND window) const {
		HMENU menu = CreateMenu();
		HMENU file = CreatePopupMenu(), settings = CreatePopupMenu(), themes = CreatePopupMenu(), help = CreatePopupMenu();
		AppendMenuW(file,MF_STRING,IDM_DIRECT,labels::directMenu);
		AppendMenuW(file,MF_STRING,IDM_LOCAL,labels::localMenu);
		AppendMenuW(file,MF_SEPARATOR,0,nullptr);
		AppendMenuW(file,MF_STRING,IDC_SAVE,labels::saveMenu);
		AppendMenuW(file,MF_STRING,IDC_COPY,labels::copyMenu);
		AppendMenuW(file,MF_SEPARATOR,0,nullptr);
		AppendMenuW(file,MF_STRING,IDM_EXIT,labels::exitMenu);
		AppendMenuW(themes,MF_STRING,IDM_SYSTEM,labels::automatic);
		AppendMenuW(themes,MF_STRING,IDM_LIGHT,labels::light);
		AppendMenuW(themes,MF_STRING,IDM_DARK,labels::dark);
		AppendMenuW(settings,MF_POPUP,reinterpret_cast<UINT_PTR>(themes),labels::themeMenu);
		AppendMenuW(settings,MF_STRING,IDM_COMPACT,labels::compact);
		AppendMenuW(help,MF_STRING,IDM_EXPLAIN,labels::explainMenu);
		AppendMenuW(help,MF_STRING,IDC_INFO_BUTTON,labels::aboutMenu);
		AppendMenuW(menu,MF_POPUP,reinterpret_cast<UINT_PTR>(file),labels::fileMenu);
		AppendMenuW(menu,MF_POPUP,reinterpret_cast<UINT_PTR>(settings),labels::settingsMenu);
		AppendMenuW(menu,MF_POPUP,reinterpret_cast<UINT_PTR>(help),labels::helpMenu);
		// Сохраняем системное меню и его клавиатурную навигацию.
		int position = 0;
		for (auto label : {labels::fileMenu,labels::settingsMenu,labels::helpMenu}) {
			MENUITEMINFOW info{};
			info.cbSize = sizeof(info);
			info.fMask = MIIM_FTYPE | MIIM_DATA;
			info.fType = MFT_OWNERDRAW;
			info.dwItemData = reinterpret_cast<ULONG_PTR>(label);
			SetMenuItemInfoW(menu,position++,TRUE,&info);
		}
		SetMenu(window,menu);
	}

	void update_Menu(HWND window) const {
		HMENU settings = GetSubMenu(GetMenu(window),1);
		CheckMenuRadioItem(GetSubMenu(settings,0),IDM_SYSTEM,IDM_DARK,mode,MF_BYCOMMAND);
		CheckMenuItem(settings,IDM_COMPACT,MF_BYCOMMAND | (compact ? MF_CHECKED : MF_UNCHECKED));
	}
};
