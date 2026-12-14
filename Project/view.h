#pragma once
#include "resource.h"

#include "preferences.h"

struct Interface {
	HWND window{}, host{}, scan{}, list{}, clients{}, username{}, connect{}, direct{}, save{}, copy{};
	HFONT normal{}, bold{},  small{};
	int dpi = 96, width = 0, height = 0;
	wstring local = get_LocalSystem(), notice;
	Session session;
	Worker worker;
	bool closing = false;
	Preferences preferences;
	HBRUSH menuBrush = nullptr;

	void measure_Menu(MEASUREITEMSTRUCT& item) const {
		HDC canvas = GetDC(window);
		auto original = SelectObject(canvas,normal);
		RECT bounds{};
		DrawTextW(canvas,reinterpret_cast<LPCWSTR>(item.itemData),-1,&bounds,DT_CALCRECT|DT_SINGLELINE);
		SelectObject(canvas,original);
		ReleaseDC(window,canvas);
		item.itemWidth = bounds.right+scale(9);
		item.itemHeight = scale(26);
	}

	void draw_Menu(const DRAWITEMSTRUCT& item) const {
		int saved = SaveDC(item.hDC);
		bool active = item.itemState & (ODS_HOTLIGHT|ODS_SELECTED);
		SetDCBrushColor(item.hDC,active ? colors.selected : colors.bar);
		FillRect(item.hDC,&item.rcItem,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
		SelectObject(item.hDC,normal);
		SetTextColor(item.hDC,colors.ink);
		SetBkMode(item.hDC,TRANSPARENT);
		auto bounds = item.rcItem;
		DrawTextW(item.hDC,reinterpret_cast<LPCWSTR>(item.itemData),-1,&bounds,
			DT_CENTER|DT_VCENTER|DT_SINGLELINE|((item.itemState&ODS_NOACCEL) ? DT_HIDEPREFIX : 0));
		RestoreDC(item.hDC,saved);
	}
	Palette colors = day;

	void apply_Theme() {
		BOOL dark = preferences.dark();
		colors = dark ? night : day;
		// В старых сборках Windows рамка остаётся системной.
		if (FAILED(DwmSetWindowAttribute(window,20,&dark,sizeof(dark))))
			DwmSetWindowAttribute(window,19,&dark,sizeof(dark));
		MENUINFO info{};
		info.cbSize = sizeof(info);
		info.fMask = MIM_BACKGROUND;
		info.hbrBack = CreateSolidBrush(colors.bar);
		if (SetMenuInfo(GetMenu(window),&info)) {
			if (menuBrush) DeleteObject(menuBrush);
			menuBrush = info.hbrBack;
		} else DeleteObject(info.hbrBack);
		preferences.update_Menu(window);
		DrawMenuBar(window);
		SendMessageW(list,LB_SETITEMHEIGHT,0,scale(preferences.compact ? 22 : 29));
		RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE|RDW_FRAME|RDW_ALLCHILDREN);
	}

	void refresh_Rows() {
		auto selected = SendMessageW(list,LB_GETCURSEL,0,0);
		auto first = SendMessageW(list,LB_GETTOPINDEX,0,0);
		SendMessageW(list,WM_SETREDRAW,FALSE,0);
		SendMessageW(list,LB_RESETCONTENT,0,0);
		for (size_t index=0; index<session.total(); ++index) {
			auto caption = std::to_wstring(session.service_At(index).port)+L" "+session.service_At(index).name+L" ";
			caption += index < session.results.size() ? session.results[index].status(session.uncertain()) :
				(busy() && index==session.results.size() ? labels::checking : labels::pending);
			SendMessageW(list,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(caption.c_str()));
		}
		SendMessageW(list,LB_SETCURSEL,selected,0);
		SendMessageW(list,LB_SETTOPINDEX,first,0);
		SendMessageW(list,WM_SETREDRAW,TRUE,0);
		InvalidateRect(list,nullptr,TRUE);
	}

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
		preferences.load();
		preferences.install_Menu(window);
		host = control(L"EDIT",L"",IDC_HOST_INPUT,ES_AUTOHSCROLL);
		SendMessageW(host,EM_SETCUEBANNER,TRUE,reinterpret_cast<LPARAM>(labels::hint));
		SendMessageW(host,EM_SETLIMITTEXT,512,0);
		scan = control(L"BUTTON",labels::start,IDC_SCAN_BUTTON,BS_OWNERDRAW);
		list = control(L"LISTBOX",L"",IDC_RESULT_LISTBOX,LBS_OWNERDRAWFIXED|LBS_HASSTRINGS|LBS_NOINTEGRALHEIGHT|WS_VSCROLL);

		direct = control(L"BUTTON",labels::direct,IDM_DIRECT,BS_OWNERDRAW);
		copy = control(L"BUTTON",labels::copy,IDC_COPY,BS_OWNERDRAW);
		save = control(L"BUTTON",labels::save,IDC_SAVE,BS_OWNERDRAW);
		clients = control(L"COMBOBOX",L"",IDC_CONNECT_LISTBOX,CBS_DROPDOWNLIST|CBS_OWNERDRAWFIXED|CBS_HASSTRINGS|WS_VSCROLL);
		SendMessageW(clients,CB_SETITEMHEIGHT,-1,scale(24));
		username = control(L"EDIT",L"",IDC_USER_INPUT,ES_AUTOHSCROLL);
		SendMessageW(username,EM_SETCUEBANNER,TRUE,reinterpret_cast<LPARAM>(labels::username));
		SendMessageW(username,EM_SETLIMITTEXT,128,0);
		connect = control(L"BUTTON",labels::connect,IDC_CONNECT_BUTTON,BS_OWNERDRAW);
		apply_Theme();
		refresh_Rows();
		return host && scan && list && clients && username && connect && direct && save && copy;
	}

	void release() {
		if (menuBrush) DeleteObject(menuBrush);
		for (auto handle : {normal,bold,small}) DeleteObject(handle);
	}

	void move(HWND child,int left,int top,int span,int depth) const {
		MoveWindow(child,scale(left),scale(top),scale(span),scale(depth),TRUE);
	}

	void layout(int pixelsWide, int pixelsHigh) {
		width = MulDiv(pixelsWide,96,dpi);
		height = MulDiv(pixelsHigh,96,dpi);
		move(host,111,17,width-277,22);
		move(scan,width-142,10,128,33);
		move(direct,width-403,51,144,29);
		move(copy,width-252,51,116,29);
		move(save,width-129,51,115,29);
		move(list,0,119,width,std::max(1,height-214));
		move(clients,14,height-66,(width-186)/2,230);
		move(username,32+(width-186)/2,height-61,(width-186)/2-18,22);
		move(connect,width-158,height-68,144,32);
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
		const auto& style = colors;
		panel(canvas,-1,-1,width+2,height+2,style.bar,style.bar,0);
		label(canvas,labels::host,14,9,99,44,normal,style.ink);
		panel(canvas,103,10,width-152,43,style.surface,GetFocus()==host ? style.accent : style.edge,5);
		const auto& state = session;
		wstring target = state.address.empty() ? (busy() ? wstring(labels::wait) : local) : state.address + (state.singlePort ? wstring() : L"    " + state.get_System());
		label(canvas,target,14,48,width-410,82,normal,style.muted);
		panel(canvas,0,88,width,119,style.bar,style.line,0);
		int column = width/3;
		label(canvas,labels::port,16,88,87,119,bold,style.ink);
		label(canvas,labels::service,101,88,column+20,119,bold,style.ink);
		label(canvas,labels::status,column+34,88,2*column-5,119,bold,style.ink);
		label(canvas,labels::reason,2*column+6,88,width-12,119,bold,style.ink);
		for (int edge : {89,column+22,2*column-6})
			panel(canvas,edge,94,edge+1,113,style.line,style.line,0);
		if (!state.results.empty()) {
			int end = width*static_cast<int>(state.results.size())/static_cast<int>(session.total());
			panel(canvas,0,86,end,88,style.accent,style.accent,0);
		}
		panel(canvas,0,height-96,width,height-95,style.line,style.line,0);
		label(canvas,labels::connection,14,height-94,186,height-68,small,style.muted);
		int fieldStart = 24+(width-186)/2;
		if (IsWindowEnabled(username)) {
			label(canvas,labels::username,fieldStart,height-94,width-170,height-68,small,style.muted);
			panel(canvas,fieldStart,height-67,width-170,height-36,style.surface,GetFocus()==username ? style.accent : style.edge,5);
		} else if (IsWindowEnabled(clients)) {
			label(canvas,labels::password,fieldStart,height-68,width-166,height-36,small,style.muted);
		}
		panel(canvas,0,height-27,width,height-26,style.line,style.line,0);
		wstring message = notice;
		if (message.empty()) message = state.error;
		if (message.empty() && state.uncertain()) message = labels::warning;
		if (message.empty() && state.singlePort && state.phase==Phase::complete) message = labels::singleInfo;
		if (message.empty()) {
			label(canvas,busy() && worker.cancelled ? labels::stopping : state.get_Status(),14,height-26,width-280,height,small,style.ink);
			label(canvas,state.get_Summary(),width-280,height-26,width-14,height,small,style.ink,DT_RIGHT);
		} else label(canvas,message,14,height-26,width-10,height,small,style.ink);
	}

	void draw_Row(HDC canvas,UINT index,int span,int depth,bool selected) const {
		if (index>=session.total()) return;
		const auto& style = colors;
		auto fill = selected ? style.selected : style.surface;
		panel(canvas,0,0,span+1,depth+1,fill,fill,0);
		int column = width/3;
		bool complete = index<session.results.size();
		bool current = busy() && index==session.results.size();
		const auto& service = session.service_At(index);
		label(canvas,std::to_wstring(service.port),16,0,86,depth,normal,style.ink);
		label(canvas,service.name,101,0,column+20,depth,normal,style.ink);
		if (complete) {
			const auto& row = session.results[index];
			bool uncertain = session.uncertain();
			COLORREF color = uncertain || row.outcome==Outcome::failure ? style.danger :
				row.accepted() ? style.good : style.ink;
			label(canvas,row.status(uncertain),column+34,0,2*column-6,depth,row.accepted() ? bold : normal,color);
			label(canvas,row.detail(),2*column+6,0,span-4,depth,small,style.muted);
		} else {
			label(canvas,current ? labels::checking : labels::pending,column+34,0,2*column-6,depth,
				normal,current ? style.accent : style.muted);
		}
	}

	void draw(const DRAWITEMSTRUCT& item) const {
		const auto& style = colors;
		bool focused = (item.itemState & ODS_FOCUS) != 0;
		bool disabled = (item.itemState & ODS_DISABLED) != 0;
		bool pressed = (item.itemState & ODS_SELECTED) != 0;
		HDC canvas = item.hDC;
		int saved = SaveDC(canvas);
		SetViewportOrgEx(canvas,item.rcItem.left,item.rcItem.top,nullptr);
		int span = MulDiv(item.rcItem.right-item.rcItem.left,96,dpi);
		int depth = MulDiv(item.rcItem.bottom-item.rcItem.top,96,dpi);
		if (item.hwndItem==list) {
			draw_Row(canvas,item.itemID,span,depth,pressed);
		} else if (item.hwndItem==clients) {
			auto fill = pressed ? style.selected : style.surface;
			panel(canvas,0,0,span+1,depth+1,fill,fill,0);
			if (item.itemID!=UINT(-1)) {
				auto length = SendMessageW(clients,CB_GETLBTEXTLEN,item.itemID,0);
				if (length>=0) {
					wstring text(length+1,0);
					SendMessageW(clients,CB_GETLBTEXT,item.itemID,reinterpret_cast<LPARAM>(text.data()));
					label(canvas,text,6,0,span-4,depth,normal,disabled ? style.muted : style.ink);
				}
			}
		} else {
			bool primary = item.hwndItem==scan && !disabled && !pressed;
			auto fill = primary ? style.accent : pressed ? style.selected : disabled ? style.bar : style.surface;
			auto color = primary ? style.actionText : disabled ? style.muted : style.ink;
			panel(canvas,-1,-1,span+2,depth+2,style.bar,style.bar,0);
			panel(canvas,0,0,span,depth,fill,primary ? fill : disabled ? style.line : style.edge,5);
			label(canvas,read_Text(item.hwndItem),0,0,span,depth,normal,color,DT_CENTER);
		}
		RestoreDC(canvas,saved);
		if (focused) {
			RECT focus = item.rcItem;
			InflateRect(&focus,-3,-3);
			DrawFocusRect(canvas,&focus);
		}
	}
};
