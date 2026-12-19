#pragma once
#include <Arduino.h>
#include <functional>
#include <map>
#include <string>
#include <vector>
enum HTTPMethod { HTTP_ANY, HTTP_GET, HTTP_POST, HTTP_PUT, HTTP_DELETE };
struct EmuRequest {
  HTTPMethod method = HTTP_GET;
  std::string path, body;
  std::map<std::string, std::string> headers;  // Kleinbuchstaben
  std::map<std::string, std::string> params;   // Query-Parameter
};
struct EmuResponse {
  int code = 500;
  std::string type, body;
  std::vector<std::pair<std::string, std::string>> headers;
};
class WebServer {
 public:
  explicit WebServer(int) {}
  String hostHeader();
  String header(const char*);
  String arg(const char*);
  HTTPMethod method();
  void send(int, const char*, const String&);
  void send(int);
  void send_P(int, const char*, const char*, size_t);
  void sendHeader(const char*, const String&);
  void on(const char* uri, HTTPMethod, std::function<void()> fn) { routes_[uri] = fn; }
  void onNotFound(std::function<void()> fn) { notFound_ = fn; }
  void begin();
  void handleClient();
  void collectHeaders(const char**, size_t) {}
 private:
  std::map<std::string, std::function<void()>> routes_;
  std::function<void()> notFound_;
  EmuRequest* req_ = nullptr;
  EmuResponse* res_ = nullptr;
};
