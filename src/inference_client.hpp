#pragma once

#include <curl/curl.h>
#include <string>

class CurlRuntime {
public:
    CURLcode code = curl_global_init(CURL_GLOBAL_DEFAULT);

    ~CurlRuntime() {
        if (code == CURLE_OK) {
            curl_global_cleanup();
        }
    }
};

inline size_t write_callback(
    char* ptr,
    size_t size,
    size_t nmemb,
    void* userdata
) {
    size_t bytes = size * nmemb;
    auto* response = static_cast<std::string*>(userdata);

    try {
        response->append(ptr, bytes);
    } catch (...) {
        return 0;
    }

    return bytes;
}

inline bool request_inference(
    const std::string& text,
    std::string& response
) {
    CURL* curl = curl_easy_init();

    if (!curl) {
        return false;
    }

    response.clear();

    curl_easy_setopt(curl, CURLOPT_URL,
                     "http://127.0.0.1:9000/predict");

    curl_easy_setopt(curl, CURLOPT_POST, 1L);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, text.c_str());
    curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE_LARGE,
                     static_cast<curl_off_t>(text.size()));

    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_callback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);

    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, 1000L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, 10000L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);

    CURLcode result = curl_easy_perform(curl);

    long status = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);

    curl_easy_cleanup(curl);

    return result == CURLE_OK && status == 200;
}