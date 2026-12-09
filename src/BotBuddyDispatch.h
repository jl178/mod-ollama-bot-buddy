#pragma once

#include <cstdint>
#include <string>
#include <vector>

// One bot the speaker is allowed to command, resolved on the world thread.
struct BotBuddyTarget
{
    uint64_t    guid = 0;
    std::string name;
    std::string className;   // lower case
    std::string role;        // "tank", "healer" or "dps"
};

struct BotBuddyRequest
{
    uint64_t    speakerGuid = 0;
    uint32_t    chatType    = 0;
    bool        ungrouped   = false;   // target is outside the speaker's group
    std::string message;
    std::string prompt;
    std::vector<BotBuddyTarget> targets;

    // Endpoint, copied from config at submit time so the worker thread never
    // reads a config string that a reload might be reassigning.
    std::string url;
    std::string model;
    uint32_t    timeoutSeconds = 20;
    uint32_t    numCtx         = 4096;
};

struct BotBuddyCompletion
{
    BotBuddyRequest request;
    bool            ok = false;
    std::string     response;   // the model's JSON text, or an error description
};

void BotBuddyDispatch_Start();
void BotBuddyDispatch_Stop();

// World thread. False when the queue is full.
bool BotBuddyDispatch_Submit(BotBuddyRequest&& request);

// World thread. Moves finished work out for delivery.
std::vector<BotBuddyCompletion> BotBuddyDispatch_Drain();
