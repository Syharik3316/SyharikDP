bool scan_Port(const std::string& ip_address, int port) {
	SOCKET connection = socket(AF_INET, SOCK_STREAM, 0);
	if (connection == INVALID_SOCKET) return false;
	sockaddr_in server{};
	server.sin_family = AF_INET;
	server.sin_port = htons(port);
	server.sin_addr.s_addr = inet_addr(ip_address.c_str());
	u_long mode = 1;
	if (ioctlsocket(connection, FIONBIO, &mode) != 0) {
		closesocket(connection);
		return false;
	}
	connect(connection, (struct sockaddr *)&server, sizeof(server));
	fd_set fdset;
	FD_ZERO(&fdset);
	FD_SET(connection, &fdset);
	timeval timeout;
	timeout.tv_sec = 0;
	timeout.tv_usec = 500000;
	if (select(0, NULL, &fdset, NULL, &timeout) > 0) {
		int so_error = SOCKET_ERROR;
		int optionLength = sizeof(so_error);
		int optionStatus = getsockopt(connection, SOL_SOCKET, SO_ERROR, (char*)&so_error, &optionLength);
		closesocket(connection);
		return optionStatus == 0 && so_error == 0;
	}
	closesocket(connection);
	return false;
}
