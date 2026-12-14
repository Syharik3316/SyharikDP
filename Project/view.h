#pragma once
#include "resource.h"

namespace theme {
	constexpr COLORREF navy = RGB(19,35,58), ink = RGB(28,46,71), muted = RGB(80,100,124);
	constexpr COLORREF blue = RGB(33,87,208), mint = RGB(73,228,190), white = RGB(255,255,255);
	constexpr COLORREF background = RGB(239,243,249), line = RGB(216,225,237), pale = RGB(245,248,253);
	constexpr COLORREF green = RGB(0,115,87), danger = RGB(176,48,54), soft = RGB(195,210,232);
}

struct Interface {
	HWND window{}, host{}, scan{}, list{}, clients{}, username{}, connect{}, about{}, save{}, copy{};
	HFONT normal{}, bold{}, title{}, heading{}, small{};
	int dpi = 96, width = 0, height = 0;
	wstring local = get_LocalSystem(), notice;
	Session session;
	Worker worker;
	bool closing = false;

	bool busy() const { return session.phase == Phase::running; }
	int scale(int units) const { return MulDiv(units, dpi, 96); }
	HFONT font(int size, int weight) const {
		return CreateFontW(-scale(size),0,0,0,weight,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
	}

	HWND control(const wchar_t* type, const wchar_t* caption, int id, DWORD style) {
		HWND child = CreateWindowExW(0,type,caption,WS_CHILD|WS_VISIBLE|WS_TABSTOP|style,0,0,0,0,
			window,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),GetModuleHandleW(nullptr),nullptr);
		SendMessageW(child,WM_SETFONT,reinterpret_cast<WPARAM>(normal),FALSE);
		return child;
	}

	bool create() {
		HDC screen = GetDC(window);
		dpi = GetDeviceCaps(screen,LOGPIXELSY);
		ReleaseDC(window,screen);
		normal = font(15,400);
		bold = font(15,600);
		small = font(13,500);
		heading = font(19,600);
		title = font(25,700);
		host = control(L"EDIT",L"",IDC_HOST_INPUT,ES_AUTOHSCROLL);
		SendMessageW(host,EM_SETCUEBANNER,TRUE,reinterpret_cast<LPARAM>(labels::hint));
		SendMessageW(host,EM_SETLIMITTEXT,512,0);
		scan = control(L"BUTTON",labels::start,IDC_SCAN_BUTTON,BS_OWNERDRAW);
		list = control(L"LISTBOX",L"",IDC_RESULT_LISTBOX,LBS_OWNERDRAWFIXED|LBS_HASSTRINGS|LBS_NOINTEGRALHEIGHT|WS_VSCROLL);
		SendMessageW(list,LB_SETITEMHEIGHT,0,scale(34));
		copy = control(L"BUTTON",labels::copy,IDC_COPY,BS_OWNERDRAW);
		save = control(L"BUTTON",labels::save,IDC_SAVE,BS_OWNERDRAW);
		clients = control(L"COMBOBOX",L"",IDC_CONNECT_LISTBOX,CBS_DROPDOWNLIST|WS_VSCROLL);
		SendMessageW(clients,CB_SETITEMHEIGHT,-1,scale(28));
		username = control(L"EDIT",L"",IDC_USER_INPUT,ES_AUTOHSCROLL);
		SendMessageW(username,EM_SETCUEBANNER,TRUE,reinterpret_cast<LPARAM>(labels::username));
		SendMessageW(username,EM_SETLIMITTEXT,128,0);
		connect = control(L"BUTTON",labels::connect,IDC_CONNECT_BUTTON,BS_OWNERDRAW);
		about = control(L"BUTTON",labels::about,IDC_INFO_BUTTON,BS_OWNERDRAW);
		return host && scan && list && clients && username && connect && about && save && copy;
	}

	void release() {
		for (auto handle : {normal,bold,small,heading,title}) DeleteObject(handle);
	}

	void move(HWND child,int left,int top,int span,int depth) const {
		MoveWindow(child,scale(left),scale(top),scale(span),scale(depth),TRUE);
	}

	void layout(int pixelsWide, int pixelsHigh) {
		width = MulDiv(pixelsWide,96,dpi);
		height = MulDiv(pixelsHigh,96,dpi);
		move(about,width-158,20,134,36);
		move(host,56,145,width-285,24);
		move(scan,width-202,134,158,42);
		move(copy,width-318,226,137,35);
		move(save,width-171,226,127,35);
		move(list,44,340,width-88,std::max(1,height-503));
		move(clients,44,height-94,(width-268)/2,230);
		move(username,68+(width-268)/2,height-86,(width-268)/2-26,23);
		move(connect,width-204,height-98,160,42);
		InvalidateRect(window,nullptr,FALSE);
	}

	void panel(HDC canvas,int left,int top,int right,int bottom,COLORREF fill,COLORREF border,int radius=10) const {
		auto oldBrush = SelectObject(canvas,GetStockObject(DC_BRUSH));
		auto oldPen = SelectObject(canvas,GetStockObject(DC_PEN));
		SetDCBrushColor(canvas,fill);
		SetDCPenColor(canvas,border);
		RoundRect(canvas,scale(left),scale(top),scale(right),scale(bottom),scale(radius),scale(radius));
		SelectObject(canvas,oldBrush);
		SelectObject(canvas,oldPen);
	}

	void label(HDC canvas,const wstring& text,int left,int top,int right,int bottom,HFONT type,COLORREF color,UINT align=DT_LEFT) const {
		RECT box{scale(left),scale(top),scale(right),scale(bottom)};
		auto old = SelectObject(canvas,type);
		SetTextColor(canvas,color);
		SetBkMode(canvas,TRANSPARENT);
		DrawTextW(canvas,text.c_str(),-1,&box,DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX|align);
		SelectObject(canvas,old);
	}

	void paint(HDC canvas) const {
		using namespace theme;
		panel(canvas,-1,-1,width+2,height+2,background,background,0);
		panel(canvas,-1,-1,width+2,76,navy,navy,0);
		// Знак приложения повторяет три полосы индикатора связи.
		for (int index=0; index<3; ++index)
			panel(canvas,28+index*11,41-index*9,35+index*11,54,mint,mint,5);
		label(canvas,labels::title,72,0,216,76,title,white);
		label(canvas,labels::subtitle,226,2,width-170,76,normal,soft);
		panel(canvas,24,94,width-24,198,white,line,18);
		label(canvas,labels::host,44,101,width/2,132,bold,ink);
		label(canvas,local,width/2,101,width-44,132,small,muted,DT_RIGHT);
		panel(canvas,44,134,width-216,176,white,GetFocus()==host ? blue : line);
		panel(canvas,24,214,width-24,height-150,white,line,18);
		label(canvas,labels::report,44,221,173,265,heading,ink);
		const auto& state = session;
		bool error = state.phase==Phase::error;
		auto badge = error ? danger : (state.phase==Phase::complete ? green : blue);
		panel(canvas,178,230,301,258,error ? RGB(255,235,235) : pale,pale,24);
		label(canvas,busy() && worker.cancelled ? labels::stopping : state.get_Status(),178,229,301,257,bold,badge,DT_CENTER);
		if (!state.address.empty())
			label(canvas,state.address + L"   /   " + state.get_System(),44,264,width-290,294,small,muted);
		else label(canvas,state.host,44,264,width-290,294,normal,muted);
		label(canvas,state.get_Summary(),width-290,264,width-44,294,small,muted,DT_RIGHT);
		panel(canvas,44,298,width-44,301,line,line,0);
		if (!state.results.empty()) {
			int end = 44 + (width-88)*static_cast<int>(state.results.size())/static_cast<int>(std::size(services));
			panel(canvas,44,298,end,301,blue,blue,0);
		}
		label(canvas,labels::port,58,304,154,340,bold,muted);
		label(canvas,labels::service,158,304,width/2+42,340,bold,muted);
		label(canvas,labels::status,width/2+50,304,width-50,340,bold,muted);
		if (state.results.empty())
			label(canvas,error ? state.error : (busy() ? labels::wait : labels::empty),38,340,width-38,height-163,normal,error?danger:muted,DT_CENTER);
		panel(canvas,24,height-136,width-24,height-38,white,line,18);
		label(canvas,labels::connection,44,height-133,222,height-99,bold,ink);
		label(canvas,labels::password,222,height-133,width-44,height-99,small,muted,DT_RIGHT);
		int fieldStart = 56+(width-268)/2;
		if (IsWindowEnabled(username)) panel(canvas,fieldStart,height-96,fieldStart+(width-268)/2-2,height-58,white,GetFocus()==username ? blue : line);
		else if (IsWindowEnabled(clients)) label(canvas,labels::noUser,fieldStart,height-96,width-218,height-58,small,muted,DT_CENTER);
		label(canvas,notice.empty() ? state.host : notice,28,height-38,width-28,height,small,muted);
	}

	void draw(const DRAWITEMSTRUCT& item) const {
		using namespace theme;
		bool focused = (item.itemState & ODS_FOCUS) != 0;
		bool disabled = (item.itemState & ODS_DISABLED) != 0;
		bool pressed = (item.itemState & ODS_SELECTED) != 0;
		HDC canvas = item.hDC;
		int saved = SaveDC(canvas);
		SetViewportOrgEx(canvas,item.rcItem.left,item.rcItem.top,nullptr);
		int span = MulDiv(item.rcItem.right-item.rcItem.left,96,dpi);
		int depth = MulDiv(item.rcItem.bottom-item.rcItem.top,96,dpi);
		if (item.hwndItem == list) {
			if (item.itemID < session.results.size()) {
				const auto& row = session.results[item.itemID];
				auto fill = pressed ? RGB(223,235,255) : (item.itemID%2 ? white : pale);
				panel(canvas,0,0,span+1,depth+1,fill,fill,0);
				label(canvas,std::to_wstring(row.service.port),14,0,108,depth,bold,ink);
				label(canvas,row.service.name,114,0,width/2-2,depth,normal,ink);
				label(canvas,row.open ? labels::open : labels::missing,width/2+6,0,span-6,depth,
					row.open ? bold : normal,row.open ? green : muted);
			}
		} else {
			bool primary = item.hwndItem==scan || item.hwndItem==connect;
			bool dark = item.hwndItem==about;
			auto fill = disabled ? background : pressed ? (primary?navy:line) :
				dark ? RGB(40,59,86) : primary ? (item.hwndItem==scan && busy()?danger:blue) : pale;
			auto color = disabled ? muted : (primary || (dark && !pressed)) ? white : ink;
			panel(canvas,-1,-1,span+2,depth+2,dark?navy:white,dark?navy:white,0);
			panel(canvas,0,0,span,depth,fill,primary || dark ? fill : line,12);
			label(canvas,read_Text(item.hwndItem),0,0,span,depth,bold,color,DT_CENTER);
		}
		RestoreDC(canvas,saved);
		if (focused) {
			RECT focus = item.rcItem;
			InflateRect(&focus,-3,-3);
			DrawFocusRect(canvas,&focus);
		}
	}
};
