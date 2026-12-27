#include "inference_client.hpp"
#include "http_request.hpp"
#include "thread_pool.hpp"
#include <iostream>
#include <cstdio>
#include <sys/socket.h>
#include <unistd.h>
#include <netinet/in.h>
#include <string>
#include <thread>
#include <sys/epoll.h>
#include <fcntl.h>
#include <cerrno>
#include <sstream>
#include <string>
#include <chrono>
#include <mutex>

std::mutex log_mutex;  // 日志互斥锁
// 把接收数据、构造 HTTP 响应、发送数据、关闭客户端连接的逻辑封装起来。
void handle_client(int client_fd) {

    auto start = std::chrono::steady_clock::now();

    HttpRequest request;

    std::string status;
    std::string content_type = "text/plain";
    std::string body;

    if (!read_http_request(client_fd, request)) {
        status = "400 Bad Request";
        body = "Invalid HTTP request";
    }
    else if (request.method == "GET" && request.path == "/") {
        status = "200 OK";
        body = "Hello InferServer";
    }
    else if (request.method == "GET" && request.path == "/health") {
        status = "200 OK";
        content_type = "application/json";
        body = "{\"status\":\"ok\"}";
    }
    else if (request.method == "POST" && request.path == "/infer") {
        if (request.body.empty()) {
            status = "400 Bad Request";
            body = "Input cannot be empty";
        } else {
            content_type = "application/json";

if (request_inference(request.body, body)) {
    status = "200 OK";
} else {
    status = "502 Bad Gateway";
    body = "{\"error\":\"Inference service unavailable\"}";
}
        }
    }
    else {
        status = "404 Not Found";
        body = "Not Found";
    }

    std::string response =
        "HTTP/1.1 " + status + "\r\n"
        "Content-Type: " + content_type + "\r\n"
        "Content-Length: " + std::to_string(body.size()) + "\r\n"
        "Connection: close\r\n"
        "\r\n" + body;

    size_t total = 0;

    while (total < response.size()) {
        ssize_t n = send(
            client_fd,
            response.data() + total,
            response.size() - total,
            MSG_NOSIGNAL
        );

        if (n < 0 && errno == EINTR) {
            continue;
        }

        if (n <= 0) {
            break;
        }

        total += n;
    }

    close(client_fd);

    //计算请求处理耗时
    auto end = std::chrono::steady_clock::now();

double elapsed = std::chrono::duration<double, std::milli>(
    end - start
).count();

{
    std::lock_guard<std::mutex> lock(log_mutex);

    std::cout << "[HTTP] "
              << request.method << " "
              << request.path << " | "
              << status << " | "
              << elapsed << " ms"
              << std::endl;
}
}


// 监听并接受客户端连接
int main() {
    CurlRuntime curl_runtime;

if (curl_runtime.code != CURLE_OK) {
    std::cerr << "Failed to initialize curl\n";
    return 1;
}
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

// 创建 epoll 实例
int epoll_fd = epoll_create1(0);

if (epoll_fd == -1) {
    perror("epoll_create1");
    close(server_fd);
    return 1;
}

std::cout << "epoll created successfully\n";

// 将监听套接字注册到 epoll
epoll_event event{};

event.events = EPOLLIN;  // 我们关注可读事件。对于监听套接字，可读意味着通常有新连接等待接受。
event.data.fd = server_fd;

if (epoll_ctl(epoll_fd, EPOLL_CTL_ADD,
              server_fd, &event) == -1) {
    perror("epoll_ctl");
    close(epoll_fd);
    close(server_fd);
    return 1;
}

std::cout << "Server registered to epoll\n";


// 将监听套接字设置为非阻塞模式
int flags = fcntl(server_fd, F_GETFL, 0);

if (flags == -1 ||
    fcntl(server_fd, F_SETFL, flags | O_NONBLOCK) == -1) {
    perror("fcntl");
    close(epoll_fd);
    close(server_fd);
    return 1;
}

ThreadPool pool(4);

// 1. 主线程通过 epoll_wait() 等待就绪事件
// 2. 监听套接字就绪，通过 accept() 接收新连接
// 3. 将客户端套接字注册到 epoll
// 4. 客户端数据可读时，将其移出 epoll
// 5. 提交给线程池执行 handle_client()
// 与之前最大的区别是：空闲的客户端连接不再占用工作线程。
epoll_event events[64];

while (true) {
    int n = epoll_wait(epoll_fd, events, 64, -1);

    if (n == -1) {
        if (errno == EINTR) {
            continue;
        }
        perror("epoll_wait");
        break;
    }

    for (int i = 0; i < n; ++i) {
        int fd = events[i].data.fd;

        if (fd == server_fd) {
            // 有新的客户端连接
            int client_fd = accept(server_fd, nullptr, nullptr);

            if (client_fd == -1) {
                if (errno != EAGAIN && errno != EWOULDBLOCK) {
                    perror("accept");
                }
                continue;
            }

            epoll_event client_event{};
            client_event.events = EPOLLIN;
            client_event.data.fd = client_fd;

            // 将客户端加入 epoll
            if (epoll_ctl(epoll_fd, EPOLL_CTL_ADD,
                          client_fd, &client_event) == -1) {
                perror("epoll_ctl");
                close(client_fd);
                continue;
            }

            std::cout << "Client registered to epoll\n";

        } else {
            // 客户端发生就绪事件
            if (epoll_ctl(epoll_fd, EPOLL_CTL_DEL,
                          fd, nullptr) == -1) {
                perror("epoll_ctl");
                close(fd);
                continue;
            }

            if (events[i].events & EPOLLIN) {
                bool accepted = pool.submit([fd]() {
    handle_client(fd);
});

if (!accepted) {
    const char response[] =
        "HTTP/1.1 503 Service Unavailable\r\n"
        "Content-Length: 11\r\n"
        "Connection: close\r\n"
        "\r\n"
        "Server busy";

    send(fd, response, sizeof(response) - 1,
         MSG_NOSIGNAL | MSG_DONTWAIT);

    close(fd);
}
            } else {
                close(fd);
            }
        }
    }
}

close(epoll_fd);
close(server_fd);
return 0;
}