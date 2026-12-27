#include "thread_pool.hpp"
#include <iostream>
#include <cstdio>
#include <sys/socket.h>
#include <unistd.h>
#include <netinet/in.h>
#include <string>
#include <thread>

// 把接收数据、构造 HTTP 响应、发送数据、关闭客户端连接的逻辑封装起来。
void handle_client(int client_fd) {
// 接受客户端数据
char buffer[4096];

ssize_t n = recv(client_fd, buffer, sizeof(buffer) - 1, 0);
// 参数	含义
// client_fd	         从哪个客户端接收数据
// buffer	             数据存放的缓冲区
// sizeof(buffer) - 1	 最多接收的字节数
// 0	                 使用默认接收方式
// 返回值 n：
// - 大于0：实际接收的字节数。
// - 等于0：对端正常关闭了连接。
// - 等于-1：接收失败。

if (n > 0) {
    buffer[n] = '\0';

    std::cout << "Received " << n << " bytes\n";
    std::cout << buffer << std::endl;

    // 构造 HTTP 响应体
std::string body = "Hello InferServer";

// 构造完整 HTTP 响应
std::string response =
    "HTTP/1.1 200 OK\r\n"
    "Content-Type: text/plain\r\n"
    "Content-Length: " + std::to_string(body.size()) + "\r\n"
    "Connection: close\r\n"
    "\r\n" + body;

// 发送 HTTP 响应
ssize_t sent = send(
    client_fd,
    response.c_str(),
    response.size(),
    0
);

if (sent == -1) {
    perror("send");
} else {
    std::cout << "Sent " << sent << " bytes\n";
}

} else if (n == 0) {
    std::cout << "Client disconnected\n";
} else {
    perror("recv");
}
close(client_fd);
}


// 监听并接受客户端连接
int main() {
    // 创建套接字
    int server_fd = socket(AF_INET, SOCK_STREAM, 0);// 使用ipv4 字节流 TCP

    // 检查是否创建成功
    if (server_fd == -1) {
        perror("socket");
        return 1;
    }
    std::cout << "Socket created successfully\n";
    std::cout << "fd = " << server_fd << std::endl;
    
    // 保存 IPv4 地址与端口信息
    sockaddr_in addr{};

addr.sin_family = AF_INET;  // Pv4 地址族
addr.sin_addr.s_addr = INADDR_ANY;  // 本机所有 IPv4 地址
addr.sin_port = htons(8080);  // 8080 端口 why:将16位整数从主机字节序转换成网络字节序。

    //允许服务器在满足条件时重新绑定之前使用过的地址和端口，避免残留连接状态妨碍服务器重启
    int opt = 1;

if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR,
               &opt, sizeof(opt)) == -1) {
    perror("setsockopt");
    close(server_fd);
    return 1;
}

if (bind(server_fd, (sockaddr*)&addr, sizeof(addr)) == -1) {  
// 1. 要绑定的套接字。
// 2. 要绑定的地址信息。
// 3. 地址结构体的大小
    perror("bind");
    close(server_fd);
    return 1;
}

std::cout << "Bind successfully\n";

//监听客户端链接
if (listen(server_fd, 128) == -1) {  // 将套接字转换为监听套接字，允许操作系统接收客户端的 TCP 连接请求。
    perror("listen");
    close(server_fd);
    return 1;
}

std::cout << "Server listening on port 8080\n";

ThreadPool pool(4);
while (true) {
    // 接收客户端连接
    int client_fd = accept(server_fd, nullptr, nullptr);

    if (client_fd == -1) {
        perror("accept");
        continue;
    }

    std::cout << "Client connected\n";
    pool.submit([client_fd]() {
    handle_client(client_fd);
});
}
    //  释放资源
    close(server_fd);
    return 0;
}
