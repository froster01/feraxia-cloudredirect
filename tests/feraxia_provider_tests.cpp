#include "feraxia_provider.h"
#include <filesystem>
#include <iostream>
#include <thread>

namespace {
std::string config = R"({"api_url":"https://example.test","credential":"first"})";
int calls = 0;
int status = 401;
std::string authorization;

struct Store : ITokenStore {
    std::string Read(const std::string&) override { return config; }
    bool Write(const std::string&, const std::string&) override { return false; }
    bool IsEncryptionAvailable() const override { return true; }
};

struct Transport : IHttpTransport {
    bool Init() override { return true; }
    void Shutdown() override {}
    bool IsReady() const override { return true; }
    HttpUtil::HttpResp Request(const char*, const char*, const std::string&,
                              const std::string&, const std::vector<std::string>&) override { return {}; }
    HttpUtil::HttpResp AuthenticatedGetWithRedirect(const std::string&, const std::string&,
                                                    const std::string&) override { return {}; }
    HttpUtil::HttpResp RequestUrl(const char*, const std::string&, const std::string&,
                                 const std::vector<std::string>& headers) override {
        ++calls;
        authorization = headers.back();
        return {status};
    }
};
}

std::unique_ptr<ITokenStore> CreateTokenStore() { return std::make_unique<Store>(); }
std::unique_ptr<IHttpTransport> CreateHttpTransport(const char*) { return std::make_unique<Transport>(); }
namespace Log { void Write(const char*, ...) {} }

#define CHECK(condition) do { if (!(condition)) { std::cerr << "Failed at " << __LINE__; return 1; } } while (0)
int main() {
    FeraxiaProvider provider;
    const std::string path = "1/42/state";
    std::vector<uint8_t> data;
    CHECK(provider.Init("mock-token"));
    CHECK(!provider.Download(path, data));
    CHECK(std::filesystem::is_directory("mock-token.reauth"));
    CHECK(!provider.IsAuthenticated());
    for (int i = 0; i < 100; ++i) {
        CHECK(provider.CheckExists(path) == ICloudProvider::ExistsStatus::Error);
        CHECK(!provider.Download(path, data));
        CHECK(!provider.Remove(path));
        CHECK(!provider.Upload(path, reinterpret_cast<const uint8_t*>("x"), 1));
    }
    CHECK(calls == 1);
    config = R"({"api_url":"https://other.test","credential":"second"})";
    std::this_thread::sleep_for(std::chrono::milliseconds(2050));
    CHECK(!provider.IsAuthenticated());
    config = R"({"api_url":"https://example.test","credential":"second"})";
    std::this_thread::sleep_for(std::chrono::milliseconds(2050));
    status = 500;
    CHECK(!provider.Download(path, data));
    CHECK(provider.IsAuthenticated());
    status = 200;
    CHECK(provider.Download(path, data));
    CHECK(calls == 3 && authorization == "Authorization: Bearer second");
    std::filesystem::remove("mock-token.reauth");
    provider.Shutdown();
}
