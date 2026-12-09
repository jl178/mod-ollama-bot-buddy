#include "BotBuddyConfig.h"

#include "Config.h"
#include "Log.h"

#include <algorithm>
#include <cctype>
#include <sstream>

BotBuddyConfig g_BotBuddy;

void BotBuddy_LoadConfig()
{
    BotBuddyConfig c;
    c.enable           = sConfigMgr->GetOption<bool>("BotBuddy.Enable", true);
    c.debug            = sConfigMgr->GetOption<bool>("BotBuddy.Debug", false);
    c.feedback         = sConfigMgr->GetOption<bool>("BotBuddy.Feedback", false);
    c.listenWhisper    = sConfigMgr->GetOption<bool>("BotBuddy.Listen.Whisper", true);
    c.listenParty      = sConfigMgr->GetOption<bool>("BotBuddy.Listen.Party", true);
    c.listenSay        = sConfigMgr->GetOption<bool>("BotBuddy.Listen.Say", true);
    c.allowUngrouped   = sConfigMgr->GetOption<bool>("BotBuddy.AllowUngroupedWhisper", true);
    c.sayDistance      = sConfigMgr->GetOption<float>("BotBuddy.SayDistance", 60.0f);
    c.minIntervalMs    = sConfigMgr->GetOption<uint32_t>("BotBuddy.MinIntervalMs", 1200);
    c.maxQueue         = sConfigMgr->GetOption<uint32_t>("BotBuddy.MaxQueue", 8);
    c.maxMessageLength = sConfigMgr->GetOption<uint32_t>("BotBuddy.MaxMessageLength", 200);
    c.timeoutSeconds   = sConfigMgr->GetOption<uint32_t>("BotBuddy.TimeoutSeconds", 20);
    c.delayMinMs       = sConfigMgr->GetOption<uint32_t>("BotBuddy.Realism.DelayMinMs", 500);
    c.delayMaxMs       = sConfigMgr->GetOption<uint32_t>("BotBuddy.Realism.DelayMaxMs", 2200);
    c.strangerBusyChance = sConfigMgr->GetOption<uint32_t>("BotBuddy.Realism.StrangerBusyChance", 25);
    if (c.delayMaxMs < c.delayMinMs)
        c.delayMaxMs = c.delayMinMs;
    c.numCtx           = sConfigMgr->GetOption<uint32_t>("BotBuddy.NumCtx", 4096);
    c.url              = sConfigMgr->GetOption<std::string>("BotBuddy.Url", "http://localhost:11434/api/generate");
    c.model            = sConfigMgr->GetOption<std::string>("BotBuddy.Model", "gemma3:12b-it-qat");

    std::stringstream blocked(sConfigMgr->GetOption<std::string>("BotBuddy.BlockedCommands", ""));
    std::string item;
    while (std::getline(blocked, item, ','))
    {
        const auto first = item.find_first_not_of(" \t");
        const auto last  = item.find_last_not_of(" \t");
        if (first == std::string::npos)
            continue;
        item = item.substr(first, last - first + 1);
        std::transform(item.begin(), item.end(), item.begin(),
                       [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
        c.blockedCommands.push_back(item);
    }

    g_BotBuddy = std::move(c);

    LOG_INFO("server.loading", "[Bot Buddy] Config loaded: Enable = {}, Url = {}, Model = {}, Feedback = {}, Debug = {}",
             g_BotBuddy.enable, g_BotBuddy.url, g_BotBuddy.model, g_BotBuddy.feedback, g_BotBuddy.debug);
}
