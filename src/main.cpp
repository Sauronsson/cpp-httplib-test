#include <httplib.h>
#include <nlohmann/json.hpp>
#include <prometheus/counter.h>
#include <prometheus/histogram.h>
#include <prometheus/registry.h>
#include <prometheus/text_serializer.h>

#include <chrono>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>

using json = nlohmann::json;

static constexpr const char* kVersion     = "1.0.0";
static constexpr const char* kServiceName = "cpp-httplib-server";
static constexpr int          kPort        = 8080;

// ---------------------------------------------------------------------------
// Prometheus metrics
// ---------------------------------------------------------------------------

struct AppMetrics {
    std::shared_ptr<prometheus::Registry>      registry;
    prometheus::Family<prometheus::Counter>&   requests_total;
    prometheus::Family<prometheus::Histogram>& request_duration_seconds;

    AppMetrics()
        : registry(std::make_shared<prometheus::Registry>()),
          requests_total(
              prometheus::BuildCounter()
                  .Name("http_requests_total")
                  .Help("Total HTTP requests labelled by method, path, and status code")
                  .Register(*registry)),
          request_duration_seconds(
              prometheus::BuildHistogram()
                  .Name("http_request_duration_seconds")
                  .Help("HTTP request latency in seconds labelled by method and path")
                  .Register(*registry)) {}

    void record(const std::string& method, const std::string& path,
                int status, double duration_s) {
        requests_total
            .Add({{"method", method}, {"path", path}, {"status", std::to_string(status)}})
            .Increment();

        request_duration_seconds
            .Add({{"method", method}, {"path", path}},
                 prometheus::Histogram::BucketBoundaries{
                     0.001, 0.005, 0.01, 0.025, 0.05, 0.1, 0.25, 0.5, 1.0})
            .Observe(duration_s);
    }

    std::string serialize() const {
        std::ostringstream oss;
        prometheus::TextSerializer{}.Serialize(oss, registry->Collect());
        return oss.str();
    }
};

// ---------------------------------------------------------------------------
// OpenAPI 3.0 spec (served at /openapi.json, consumed by Swagger UI)
// ---------------------------------------------------------------------------

static std::string make_openapi_json() {
    return json{
        {"openapi", "3.0.0"},
        {"info", {
            {"title",       kServiceName},
            {"version",     kVersion},
            {"description", "A minimal C++ HTTP server built with cpp-httplib"}
        }},
        {"paths", {
            {"/version", {{"get", {
                {"summary", "Service version"},
                {"tags", {"info"}},
                {"responses", {{"200", {
                    {"description", "Service name and semantic version"},
                    {"content", {{"application/json", {{"schema", {
                        {"type", "object"},
                        {"properties", {
                            {"service", {{"type", "string"}, {"example", kServiceName}}},
                            {"version", {{"type", "string"}, {"example", kVersion}}}
                        }}
                    }}}}}}
                }}}}
            }}}},
            {"/metrics", {{"get", {
                {"summary", "Prometheus metrics"},
                {"tags", {"observability"}},
                {"responses", {{"200", {
                    {"description", "Prometheus exposition format (text/plain)"},
                    {"content", {{"text/plain", {{"schema", {{"type", "string"}}}}}}}
                }}}}
            }}}},
            {"/docs", {{"get", {
                {"summary", "Swagger UI"},
                {"tags", {"documentation"}},
                {"responses", {{"200", {
                    {"description", "Interactive API documentation page"},
                    {"content", {{"text/html", {{"schema", {{"type", "string"}}}}}}}
                }}}}
            }}}}
        }}
    }.dump(2);
}

// ---------------------------------------------------------------------------
// Swagger UI HTML (loads swagger-ui from unpkg CDN, points at /openapi.json)
// ---------------------------------------------------------------------------

static std::string make_swagger_html() {
    return std::string(R"(<!DOCTYPE html>
<html>
  <head>
    <title>)") + kServiceName + R"( API Docs</title>
    <meta charset="utf-8"/>
    <meta name="viewport" content="width=device-width, initial-scale=1">
    <link rel="stylesheet" href="https://unpkg.com/swagger-ui-dist@5/swagger-ui.css">
  </head>
  <body>
    <div id="swagger-ui"></div>
    <script src="https://unpkg.com/swagger-ui-dist@5/swagger-ui-bundle.js"></script>
    <script>
      window.onload = () => SwaggerUIBundle({
        url: '/openapi.json',
        dom_id: '#swagger-ui',
        presets: [SwaggerUIBundle.presets.apis, SwaggerUIBundle.SwaggerUIStandalonePreset],
        layout: 'BaseLayout',
      });
    </script>
  </body>
</html>
)";
}

// ---------------------------------------------------------------------------
// main
// ---------------------------------------------------------------------------

int main() {
    AppMetrics     metrics;
    httplib::Server svr;

    // Returns a handler that wraps `handler`, recording Prometheus metrics
    // for the given method+path after the inner handler sets res.status.
    auto tracked = [&metrics](std::string method, std::string path, auto handler) {
        return [&metrics,
                method  = std::move(method),
                path    = std::move(path),
                handler = std::move(handler)](
                   const httplib::Request& req, httplib::Response& res) {
            const auto t0 = std::chrono::steady_clock::now();
            handler(req, res);
            const double elapsed =
                std::chrono::duration<double>(
                    std::chrono::steady_clock::now() - t0).count();
            metrics.record(method, path, res.status, elapsed);
        };
    };

    // GET /version — service name and version
    svr.Get("/version", tracked("GET", "/version",
        [](const httplib::Request&, httplib::Response& res) {
            res.set_content(
                json{{"service", kServiceName}, {"version", kVersion}}.dump(),
                "application/json");
        }));

    // GET /metrics — Prometheus exposition format
    svr.Get("/metrics", tracked("GET", "/metrics",
        [&metrics](const httplib::Request&, httplib::Response& res) {
            res.set_content(metrics.serialize(),
                            "text/plain; version=0.0.4; charset=utf-8");
        }));

    // GET /openapi.json — machine-readable OpenAPI 3.0 spec
    svr.Get("/openapi.json",
        [](const httplib::Request&, httplib::Response& res) {
            res.set_content(make_openapi_json(), "application/json");
        });

    // GET /docs — Swagger UI
    svr.Get("/docs", tracked("GET", "/docs",
        [](const httplib::Request&, httplib::Response& res) {
            res.set_content(make_swagger_html(), "text/html");
        }));

    std::cout << "Listening on http://0.0.0.0:" << kPort << '\n'
              << "  GET /version      — service version (JSON)\n"
              << "  GET /metrics      — Prometheus metrics\n"
              << "  GET /docs         — Swagger UI\n"
              << "  GET /openapi.json — OpenAPI 3.0 spec\n";

    svr.listen("0.0.0.0", kPort);
    return 0;
}
