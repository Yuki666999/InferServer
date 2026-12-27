#pragma once

#include <string>
#include <sstream>
#include <charconv>
#include <cctype>
#include <cerrno>
#include <sys/socket.h>
#include <sys/time.h>

struct HttpRequest {
    std::string method;
    std::string path;
    std::string version;
    std::string body;
};

inline bool read_http_request(int fd, HttpRequest& request) {
    // 限制请求大小
    const size_t MAX_HEADER = 8192;
    const size_t MAX_BODY = 65536;

    // 设置单次接收等待超时
    timeval timeout{5, 0};

    if (setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO,
                   &timeout, sizeof(timeout)) == -1) {
        return false;
    }

    std::string data;
    char buffer[4096];

    // 每次从客户端接收一部分数据
    auto read_more = [&]() {
        ssize_t n;

        do {
            n = recv(fd, buffer, sizeof(buffer), 0);
        } while (n == -1 && errno == EINTR);

        if (n <= 0) {
            return false;
        }

        data.append(buffer, n);
        return true;
    };

    // 读取完整请求头
    size_t header_end;

    while ((header_end = data.find("\r\n\r\n"))
            == std::string::npos) {
        if (data.size() >= MAX_HEADER || !read_more()) {
            return false;
        }
    }

    if (header_end + 4 > MAX_HEADER) {
        return false;
    }

    // 解析请求行
    std::istringstream stream(data.substr(0, header_end));
    std::string line;

    std::getline(stream, line);
    std::istringstream first_line(line);

    if (!(first_line >> request.method
                     >> request.path
                     >> request.version)) {
        return false;
    }

    // 解析 Content-Length
    size_t content_length = 0;
    bool has_length = false;

    while (std::getline(stream, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }

        size_t colon = line.find(':');

        if (colon == std::string::npos) {
            return false;
        }

        std::string name = line.substr(0, colon);

        for (auto& c : name) {
            c = std::tolower(static_cast<unsigned char>(c));
        }

        if (name == "transfer-encoding") {
            return false;
        }

        if (name == "content-length") {
            if (has_length) {
                return false;
            }

            has_length = true;
            std::string value = line.substr(colon + 1);

            size_t begin = value.find_first_not_of(" \t");
            size_t end = value.find_last_not_of(" \t");

            if (begin == std::string::npos) {
                return false;
            }

            value = value.substr(begin, end - begin + 1);

            auto result = std::from_chars(
                value.data(),
                value.data() + value.size(),
                content_length
            );

            if (result.ec != std::errc{} ||
                result.ptr != value.data() + value.size()) {
                return false;
            }
        }
    }

    if (content_length > MAX_BODY) {
        return false;
    }

    // 继续读取，直到获得完整请求体
    size_t body_start = header_end + 4;

    while (data.size() < body_start + content_length) {
        if (!read_more()) {
            return false;
        }
    }

    request.body = data.substr(body_start, content_length);

    return true;
}
// 问题	                       解决方案
// 一次 recv() 收不完整	     循环接收
// 如何判断请求头结束	     查找 \r\n\r\n
// 如何判断请求体长度	     解析 Content-Length
// 请求过大导致内存消耗 	 限制请求头和请求体大小
// 客户端一直不发送数据	     设置接收超时