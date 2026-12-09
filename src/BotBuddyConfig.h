#pragma once

#include <cstdint>
#include <string>
#include <vector>

// Settings. Loaded on the world thread; std::string values are copied into
// each request at submit time, so the worker thread never reads these.
struct BotBuddyConfig
{
    bool        enable            = true;
    bool        debug             = false;
    bool        feedback          = false;   // tell the speaker which commands ran
    bool        listenWhisper     = true;
    bool        listenParty       = true;
    bool        listenSay         = true;
    bool        allowUngrouped    = true;    // whispering a bot outside your group can ask it to group up
    float       sayDistance       = 60.0f;
    uint32_t    minIntervalMs     = 1200;    // per speaker
    uint32_t    maxQueue          = 8;
    uint32_t    maxMessageLength  = 200;
    uint32_t    timeoutSeconds    = 20;
    uint32_t    numCtx            = 4096;
    std::string url               = "http://localhost:11434/api/generate";
    std::string model             = "gemma3:12b-it-qat";
    std::vector<std::string> blockedCommands;   // catalog entries to hide, lower case
};

extern BotBuddyConfig g_BotBuddy;

void BotBuddy_LoadConfig();
