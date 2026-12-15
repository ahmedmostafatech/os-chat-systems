
#include <winsock2.h>
#include <iostream>
#include <string>
#include <thread>
#include <cstdlib>
#include <cstring>
using namespace std;

#define PORT 54000
#define MSG_SIZE 512


void receiveMessages(SOCKET chatSocket) {
    char buffer[MSG_SIZE];
   
    while (recv(chatSocket, buffer, MSG_SIZE, MSG_WAITALL) == MSG_SIZE) {
        buffer[MSG_SIZE - 1] = 0;
        cout << "Client: " << buffer << endl;
    }
    cout << "Client disconnected." << endl;
    exit(0);
}

int main() {
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);                   

    SOCKET listenSocket = socket(AF_INET, SOCK_STREAM, 0);

    sockaddr_in address = {};
    address.sin_family = AF_INET;
    address.sin_port = htons(PORT);
    address.sin_addr.s_addr = INADDR_ANY;               

    if (bind(listenSocket, (sockaddr*)&address, sizeof(address)) == SOCKET_ERROR ||
        listen(listenSocket, 1) == SOCKET_ERROR) {
        cout << "Port is busy. Is the server already running?" << endl;
        system("pause");
        return 1;
    }

    cout << "Waiting for client..." << endl;
    SOCKET chatSocket = accept(listenSocket, NULL, NULL);
    cout << "Client connected! Type a message and press Enter." << endl;

    thread receiver(receiveMessages, chatSocket);      
    receiver.detach();

    
    string message;
    while (getline(cin, message)) {
        char buffer[MSG_SIZE] = {};
        strncpy(buffer, message.c_str(), MSG_SIZE - 1);
        send(chatSocket, buffer, MSG_SIZE, 0);
    }

    closesocket(chatSocket);
    closesocket(listenSocket);
    WSACleanup();
    return 0;
}
