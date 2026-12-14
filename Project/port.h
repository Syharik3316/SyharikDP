#pragma once
#include <string>
#include <winsock2.h>
enum class Outcome { accepted, refused, timeout, failure };

inline Outcome classify_Error(int error) {
	if (error == WSAECONNREFUSED) return Outcome::refused;
	if (error == WSAETIMEDOUT) return Outcome::timeout;
	return Outcome::failure;
}

inline Outcome scan_Port(const std::string& ip_address, int port) {
	SOCKET connection = socket(AF_INET, SOCK_STREAM, 0);
	if (connection == INVALID_SOCKET) return Outcome::failure;
	sockaddr_in server{};
	server.sin_family = AF_INET;
	server.sin_port = htons(port);
	server.sin_addr.s_addr = inet_addr(ip_address.c_str());
	u_long mode = 1;
	if (ioctlsocket(connection, FIONBIO, &mode) != 0) {
		closesocket(connection);
		return Outcome::failure;
	}
	// Немедленный отказ нельзя принимать за успешное завершение ожидания.
	int status = connect(connection,reinterpret_cast<sockaddr*>(&server),sizeof(server));
	int error = status == 0 ? 0 : WSAGetLastError();
	if (error != WSAEWOULDBLOCK) {
		closesocket(connection);
		return status == 0 ? Outcome::accepted : classify_Error(error);
	}
	fd_set fdset;
	FD_ZERO(&fdset);
	FD_SET(connection, &fdset);
	timeval timeout;
	timeout.tv_sec = 0;
	timeout.tv_usec = 500000;
	fd_set exceptions = fdset;
	int ready = select(0,nullptr,&fdset,&exceptions,&timeout);
	int socketError = 0;
	int optionLength = sizeof(socketError);
	bool writable = ready > 0 && FD_ISSET(connection,&fdset) && !FD_ISSET(connection,&exceptions);
	bool known = ready > 0 && getsockopt(connection,SOL_SOCKET,SO_ERROR,
		reinterpret_cast<char*>(&socketError),&optionLength) == 0;
	closesocket(connection);
	if (!ready) return Outcome::timeout;
	if (!known) return Outcome::failure;
	if (writable && !socketError) return Outcome::accepted;
	return classify_Error(socketError);
}
