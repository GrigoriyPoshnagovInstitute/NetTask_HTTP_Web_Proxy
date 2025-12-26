#ifndef PROXY_H
#define PROXY_H

#include <winsock2.h>
#include <ws2tcpip.h>
#include <string>
#include <vector>
#include <mutex>

#pragma comment(lib, "ws2_32.lib")

class ProxyServer {
public:
    ProxyServer(int port);
    void start();

private:
    int port;
    SOCKET serverSocket;

    void handleClient(SOCKET clientSocket);
    std::string getCacheFileName(const std::string& url);
    bool parseUrl(const std::string& url, std::string& host, std::string& path, int& port);
    void sendError(SOCKET clientSocket, int code);
};

#endif