#include "proxy.h"
#include <iostream>
#include <fstream>
#include <thread>
#include <sstream>
#include <functional>
#include <direct.h>

#define BUFFER_SIZE 4096

ProxyServer::ProxyServer(int port) : port(port), serverSocket(INVALID_SOCKET) {}

void ProxyServer::start() {
    WSADATA wsaData;
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
        std::cerr << "WSAStartup failed" << std::endl;
        return;
    }

    serverSocket = socket(AF_INET, SOCK_STREAM, 0);
    if (serverSocket == INVALID_SOCKET) {
        std::cerr << "Socket creation failed" << std::endl;
        WSACleanup();
        return;
    }

    sockaddr_in serverAddr;
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_addr.s_addr = INADDR_ANY;
    serverAddr.sin_port = htons(port);

    if (bind(serverSocket, (sockaddr*)&serverAddr, sizeof(serverAddr)) == SOCKET_ERROR) {
        std::cerr << "Bind failed" << std::endl;
        closesocket(serverSocket);
        WSACleanup();
        return;
    }

    if (listen(serverSocket, SOMAXCONN) == SOCKET_ERROR) {
        std::cerr << "Listen failed" << std::endl;
        closesocket(serverSocket);
        WSACleanup();
        return;
    }

    _mkdir("cache");
    std::cout << "Proxy server started on port " << port << std::endl;

    while (true) {
        SOCKET clientSocket = accept(serverSocket, NULL, NULL);
        if (clientSocket != INVALID_SOCKET) {
            std::thread t(&ProxyServer::handleClient, this, clientSocket);
            t.detach();
        }
    }
}

std::string ProxyServer::getCacheFileName(const std::string& url) {
    std::hash<std::string> hasher;
    size_t hash = hasher(url);
    return "cache/" + std::to_string(hash) + ".tmp";
}

bool ProxyServer::parseUrl(const std::string& url, std::string& host, std::string& path, int& port) {
    size_t protocolPos = url.find("://");
    if (protocolPos == std::string::npos) return false;

    size_t hostStart = protocolPos + 3;
    size_t pathStart = url.find('/', hostStart);

    if (pathStart == std::string::npos) {
        host = url.substr(hostStart);
        path = "/";
    } else {
        host = url.substr(hostStart, pathStart - hostStart);
        path = url.substr(pathStart);
    }

    port = 80;
    size_t portPos = host.find(':');
    if (portPos != std::string::npos) {
        port = std::stoi(host.substr(portPos + 1));
        host = host.substr(0, portPos);
    }

    return true;
}

void ProxyServer::sendError(SOCKET clientSocket, int code) {
    std::string response;
    if (code == 404) response = "HTTP/1.0 404 Not Found\r\n\r\n";
    else if (code == 502) response = "HTTP/1.0 502 Bad Gateway\r\n\r\n";
    else response = "HTTP/1.0 500 Internal Server Error\r\n\r\n";
    send(clientSocket, response.c_str(), response.length(), 0);
}

void ProxyServer::handleClient(SOCKET clientSocket) {
    char buffer[BUFFER_SIZE];
    int bytesReceived = recv(clientSocket, buffer, BUFFER_SIZE - 1, 0);

    if (bytesReceived <= 0) {
        closesocket(clientSocket);
        return;
    }

    buffer[bytesReceived] = '\0';
    std::string request(buffer);

    std::stringstream ss(request);
    std::string method, url, protocol;
    ss >> method >> url >> protocol;

    if (method != "GET") {
        sendError(clientSocket, 502);
        closesocket(clientSocket);
        return;
    }

    std::string filename = getCacheFileName(url);
    std::ifstream cacheFile(filename, std::ios::binary);

    if (cacheFile.is_open()) {
        std::cout << "Cache hit: " << url << std::endl;
        while (!cacheFile.eof()) {
            cacheFile.read(buffer, BUFFER_SIZE);
            int bytesRead = cacheFile.gcount();
            if (bytesRead > 0) {
                send(clientSocket, buffer, bytesRead, 0);
            }
        }
        cacheFile.close();
    } else {
        std::cout << "Cache miss: " << url << std::endl;
        std::string host, path;
        int port;

        if (!parseUrl(url, host, path, port)) {
            sendError(clientSocket, 502);
            closesocket(clientSocket);
            return;
        }

        struct addrinfo hints = {}, *res = NULL;
        hints.ai_family = AF_INET;
        hints.ai_socktype = SOCK_STREAM;
        hints.ai_protocol = IPPROTO_TCP;

        if (getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &res) != 0) {
            sendError(clientSocket, 502);
            closesocket(clientSocket);
            return;
        }

        SOCKET serverSock = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
        if (connect(serverSock, res->ai_addr, (int)res->ai_addrlen) == SOCKET_ERROR) {
            freeaddrinfo(res);
            closesocket(serverSock);
            sendError(clientSocket, 502);
            closesocket(clientSocket);
            return;
        }
        freeaddrinfo(res);

        if (send(serverSock, buffer, bytesReceived, 0) == SOCKET_ERROR) {
            closesocket(serverSock);
            sendError(clientSocket, 502);
            closesocket(clientSocket);
            return;
        }

        std::ofstream outFile(filename, std::ios::binary);
        int remoteBytes;
        while ((remoteBytes = recv(serverSock, buffer, BUFFER_SIZE, 0)) > 0) {
            send(clientSocket, buffer, remoteBytes, 0);
            if (outFile.is_open()) {
                outFile.write(buffer, remoteBytes);
            }
        }

        outFile.close();
        closesocket(serverSock);
    }

    closesocket(clientSocket);
}