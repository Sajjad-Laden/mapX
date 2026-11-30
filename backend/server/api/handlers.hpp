// HTTP-independent API handlers: they take query parameters and return status + JSON body,
// so they can be integration-tested without opening a socket.
#pragma once
#include <map>
#include <string>

#include "routing/route_service.hpp"

namespace mapx {

using Params = std::map<std::string, std::string>;

struct HttpResult {
  int status = 200;
  std::string body;
  std::string content_type = "application/json; charset=utf-8";
};

class ApiHandlers {
 public:
  ApiHandlers(const RouteService& service, std::string version) : svc_(service), version_(std::move(version)) {}

  HttpResult health() const;
  HttpResult graph_info() const;
  HttpResult snap(const Params& p) const;
  HttpResult places(const Params& p) const;
  HttpResult route(const Params& p) const;
  HttpResult compare(const Params& p) const;
  HttpResult traffic(const Params& p) const;
  HttpResult not_found(const std::string& path) const;
  HttpResult error(int status, const std::string& code, const std::string& message) const;

 private:
  const RouteService& svc_;
  std::string version_;
  LiveTrafficProvider live_;
};

}  // namespace mapx
