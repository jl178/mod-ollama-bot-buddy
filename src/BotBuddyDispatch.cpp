#include "BotBuddyDispatch.h"
#include "BotBuddyConfig.h"

// Other modules bundle their own cpp-httplib into the same static library;
// a private namespace keeps the copies from colliding.
#define httplib botbuddy_httplib
#include <httplib.h>
#include <nlohmann/json.hpp>

#include <condition_variable>
#include <deque>
#include <mutex>
#include <regex>
#include <thread>

// IMPORTANT: the worker thread does HTTP and string work only. It never
// touches a Player, Group or any other world object -- those are not
// thread-safe. Everything it needs is copied into the request beforehand.

namespace
{
    std::mutex                      g_mutex;
    std::condition_variable         g_wake;
    std::deque<BotBuddyRequest>     g_pending;
    std::vector<BotBuddyCompletion> g_done;
    std::thread                     g_worker;
    bool                            g_running = false;

    struct Endpoint
    {
        bool        valid = false;
        bool        https = false;
        std::string host;
        int         port = 0;
        std::string path;
    };

    Endpoint ParseUrl(const std::string& url)
    {
        Endpoint out;
        static const std::regex urlRegex(R"(^(https?)://([^:/?#]+)(?::(\d+))?([/?#].*)?$)");
        std::smatch match;
        if (!std::regex_match(url, match, urlRegex))
            return out;

        out.https = (match[1].str() == "https");
        out.host  = match[2].str();
        out.port  = match[3].matched ? std::stoi(match[3].str()) : (out.https ? 443 : 80);
        out.path  = match[4].matched ? match[4].str() : "/";
        out.valid = true;
        return out;
    }

    BotBuddyCompletion Run(BotBuddyRequest&& request)
    {
        BotBuddyCompletion done;

        const Endpoint endpoint = ParseUrl(request.url);
        if (!endpoint.valid || endpoint.https)
        {
            done.response = "BotBuddy.Url must be a plain http:// Ollama /api/generate address";
            done.request  = std::move(request);
            return done;
        }

        nlohmann::json body = {
            { "model",  request.model },
            { "prompt", request.prompt },
            { "stream", false },
            { "format", "json" },
            { "options", {
                { "temperature", 0.0 },
                { "num_predict", 220 },
                { "num_ctx",     request.numCtx } } }
        };

        httplib::Client client(endpoint.host, endpoint.port);
        client.set_connection_timeout(5);
        client.set_read_timeout(request.timeoutSeconds);
        client.set_write_timeout(request.timeoutSeconds);

        const auto result = client.Post(endpoint.path, body.dump(), "application/json");
        if (!result)
        {
            done.response = "could not reach the model at " + request.url;
        }
        else if (result->status != 200)
        {
            done.response = "model returned HTTP " + std::to_string(result->status);
        }
        else
        {
            const nlohmann::json reply = nlohmann::json::parse(result->body, nullptr, false);
            if (reply.is_discarded() || !reply.contains("response") || !reply["response"].is_string())
            {
                done.response = "model reply was not understood";
            }
            else
            {
                done.ok       = true;
                done.response = reply["response"].get<std::string>();
            }
        }

        done.request = std::move(request);
        return done;
    }

    void WorkerLoop()
    {
        for (;;)
        {
            BotBuddyRequest request;
            {
                std::unique_lock<std::mutex> lock(g_mutex);
                g_wake.wait(lock, [] { return !g_running || !g_pending.empty(); });
                if (!g_running)
                    return;
                request = std::move(g_pending.front());
                g_pending.pop_front();
            }

            BotBuddyCompletion done = Run(std::move(request));

            std::lock_guard<std::mutex> lock(g_mutex);
            g_done.push_back(std::move(done));
        }
    }
}

void BotBuddyDispatch_Start()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_running)
        return;
    g_running = true;
    g_worker  = std::thread(WorkerLoop);
}

void BotBuddyDispatch_Stop()
{
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (!g_running)
            return;
        g_running = false;
    }
    g_wake.notify_all();
    if (g_worker.joinable())
        g_worker.join();
}

bool BotBuddyDispatch_Submit(BotBuddyRequest&& request)
{
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (!g_running || g_pending.size() >= g_BotBuddy.maxQueue)
            return false;
        g_pending.push_back(std::move(request));
    }
    g_wake.notify_one();
    return true;
}

std::vector<BotBuddyCompletion> BotBuddyDispatch_Drain()
{
    std::vector<BotBuddyCompletion> out;
    std::lock_guard<std::mutex> lock(g_mutex);
    out.swap(g_done);
    return out;
}
