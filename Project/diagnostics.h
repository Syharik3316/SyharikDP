#pragma once
#include "port.h"
#include <iphlpapi.h>
#include <icmpapi.h>

// Получаем тот же ответ ICMP без запуска командного интерпретатора.
int read_Ttl(IN_ADDR address) {
	HANDLE channel = IcmpCreateFile();
	if (channel == INVALID_HANDLE_VALUE) return 0;
	alignas(ICMP_ECHO_REPLY) BYTE storage[sizeof(ICMP_ECHO_REPLY) + 32 + 8]{};
	char data[32]{};
	DWORD count = IcmpSendEcho(channel, address.s_addr, data, sizeof(data), nullptr, storage, sizeof(storage), 1000);
	IcmpCloseHandle(channel);
	auto reply = reinterpret_cast<ICMP_ECHO_REPLY*>(storage);
	return count && reply->Status == IP_SUCCESS ? reply->Options.Ttl : 0;
}

void run_Check(Worker& worker, Session session) {
	try {
		ADDRINFOW hints{};
		hints.ai_family = AF_INET;
		hints.ai_socktype = SOCK_STREAM;
		ADDRINFOW* resolved = nullptr;
		if (GetAddrInfoW(session.host.c_str(), nullptr, &hints, &resolved) != 0) {
			session.error = labels::unresolved;
		} else {
			const auto address = reinterpret_cast<sockaddr_in*>(resolved->ai_addr)->sin_addr;
			FreeAddrInfoW(resolved);
			char numeric[INET_ADDRSTRLEN]{};
			if (!InetNtopA(AF_INET, &address, numeric, sizeof(numeric))) {
				session.error = labels::unresolved;
			} else if (!worker.cancelled) {
				session.address.assign(numeric, numeric + strlen(numeric));
				if (!session.singlePort) session.ttl = read_Ttl(address);
				if (session.ttl > 0) {
					session.system = session.ttl <= 64 ? labels::unixLike :
						(session.ttl <= 128 ? labels::windows : labels::router);
				}
				worker.publish(session);
				for (size_t index=0; index<session.total(); ++index) {
					const auto service = session.service_At(index);
					if (worker.cancelled) break;
					auto outcome = scan_Port(numeric, service.port);
					if (worker.cancelled) break;
					session.results.push_back({service, outcome});
					if (outcome == Outcome::accepted && service.port == 5985 && session.system == labels::windows) session.system = labels::server;
					worker.publish(session);
				}
			}
		}
	} catch (...) {
		session.error = labels::failure;
	}
	if (session.uncertain() && session.system == labels::server) session.system = labels::windows;
	session.phase = worker.cancelled ? Phase::stopped : (session.error.empty() ? Phase::complete : Phase::error);
	worker.publish(session);
}
