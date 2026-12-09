#include "BotBuddyCatalog.h"
#include "BotBuddyConfig.h"
#include "BotBuddyDispatch.h"

#include "Chat.h"
#include "Group.h"
#include "Log.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotMgr.h"
#include "ScriptMgr.h"
#include "SharedDefines.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <unordered_map>

// Natural-language control for Playerbots.
//
// A real player types something ordinary -- "ok everyone follow me",
// "brakka pull that", "want to group up?" -- by whisper, in party or raid
// chat, or in /say. The language model translates it into entries from a
// fixed catalog (BotBuddyCatalog.cpp); those are validated and handed to the
// bot through the same PlayerbotAI::HandleCommand path a typed Playerbots
// command takes, so Playerbots' own permission checks still apply and its own
// AI does the actual work.

namespace
{
    using Clock = std::chrono::steady_clock;

    std::unordered_map<uint64_t, Clock::time_point> g_lastRequest;   // world thread only

    std::string Lower(std::string s)
    {
        std::transform(s.begin(), s.end(), s.begin(),
                       [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
        return s;
    }

    const char* ClassName(uint8 classId)
    {
        switch (classId)
        {
            case CLASS_WARRIOR:      return "warrior";
            case CLASS_PALADIN:      return "paladin";
            case CLASS_HUNTER:       return "hunter";
            case CLASS_ROGUE:        return "rogue";
            case CLASS_PRIEST:       return "priest";
            case CLASS_DEATH_KNIGHT: return "death knight";
            case CLASS_SHAMAN:       return "shaman";
            case CLASS_MAGE:         return "mage";
            case CLASS_WARLOCK:      return "warlock";
            case CLASS_DRUID:        return "druid";
            default:                 return "adventurer";
        }
    }

    PlayerbotAI* BotAI(Player* player)
    {
        if (!player)
            return nullptr;
        PlayerbotAI* ai = PlayerbotsMgr::instance().GetPlayerbotAI(player);
        return (ai && ai->IsBotAI()) ? ai : nullptr;
    }

    BotBuddyTarget Describe(Player* bot)
    {
        BotBuddyTarget t;
        t.guid      = bot->GetGUID().GetRawValue();
        t.name      = bot->GetName();
        t.className = ClassName(bot->getClass());
        t.role      = PlayerbotAI::IsTank(bot) ? "tank" : (PlayerbotAI::IsHeal(bot) ? "healer" : "dps");
        return t;
    }

    std::string BuildPrompt(Player* speaker, const std::vector<BotBuddyTarget>& targets,
                            const std::string& channel, bool ungrouped, const std::string& message)
    {
        std::string roster;
        for (const BotBuddyTarget& t : targets)
            roster += "- " + t.name + " (" + t.className + ", " + t.role + ")\n";

        std::string targetName = "nothing";
        if (Unit* selected = speaker->GetSelectedUnit())
            targetName = selected->GetName();

        std::string prompt =
            "You translate what a World of Warcraft player types into commands for their bot companions. "
            "You output JSON only.\n\n"
            "COMMANDS (left side is the exact command text, right side is what it means):\n";
        prompt += BotBuddy_CatalogText(ungrouped);
        prompt += "\nBOTS THAT CAN BE COMMANDED:\n" + roster;
        prompt += "\nSITUATION:\n- Speaker: ";
        prompt += speaker->GetName();
        prompt += " (";
        prompt += ClassName(speaker->getClass());
        prompt += "). \"me\" and \"my\" in commands mean the speaker.\n";
        prompt += "- Speaker's current target: " + targetName + "\n";
        prompt += "- The message was sent as: " + channel + "\n";
        prompt +=
            "\nRULES:\n"
            "- Decide whether the message asks one or more bots to DO something in the game. Ordinary "
            "conversation, questions about opinions, greetings, jokes and anything aimed at other people is "
            "not a command: return {\"actions\":[]}.\n"
            "- Pick only commands from the list, copied exactly. Replace <...> with a value taken from the "
            "message. Never invent a command.\n"
            "- Use the fewest commands that do what was asked, in the order they should happen. Do not add "
            "commands that were not asked for.\n"
            "- Asking a bot to group up, party up or join you IS a command (invite).\n"
            "- \"bots\" is a list of bot names from the list above, or [\"all\"] when the message is for "
            "everyone or does not name anyone. A role word (tank, healer, dps) or class word means the bots "
            "with that role or class.\n"
            "- If a whisper was sent to one bot, only that bot can be commanded.\n"
            "- If you are not sure the message is a command, return {\"actions\":[]}.\n\n"
            "OUTPUT FORMAT: {\"actions\":[{\"bots\":[\"Name\"],\"commands\":[\"command\"]}]}\n\n"
            "MESSAGE: ";
        prompt += nlohmann::json(message).dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
        return prompt;
    }

    void Consider(Player* speaker, uint32 chatType, uint32 lang, const std::string& message, Player* whisperTarget)
    {
        if (!g_BotBuddy.enable || !speaker || lang == LANG_ADDON)
            return;
        if (message.empty() || message.size() > g_BotBuddy.maxMessageLength)
            return;
        if (BotAI(speaker))
            return;   // bots do not command bots
        if (BotBuddy_IsNativeCommand(message))
            return;   // Playerbots handles its own command syntax

        std::vector<BotBuddyTarget> targets;
        bool ungrouped = false;
        std::string channel;
        uint32 commandType = CHAT_MSG_WHISPER;

        Group* group = speaker->GetGroup();

        if (whisperTarget)
        {
            if (!g_BotBuddy.listenWhisper || !BotAI(whisperTarget) || !whisperTarget->IsInWorld())
                return;

            ungrouped = !(group && whisperTarget->GetGroup() == group);
            if (ungrouped && !g_BotBuddy.allowUngrouped)
                return;

            targets.push_back(Describe(whisperTarget));
            channel = "a private whisper to " + whisperTarget->GetName();
        }
        else
        {
            const bool isSay = (chatType == CHAT_MSG_SAY || chatType == CHAT_MSG_YELL);
            if (isSay ? !g_BotBuddy.listenSay : !g_BotBuddy.listenParty)
                return;
            if (!group)
                return;

            for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
            {
                Player* member = ref->GetSource();
                if (!member || member == speaker || !member->IsInWorld() || !BotAI(member))
                    continue;
                if (isSay && (member->GetMapId() != speaker->GetMapId() ||
                              !member->IsWithinDist(speaker, g_BotBuddy.sayDistance)))
                    continue;
                targets.push_back(Describe(member));
            }

            if (targets.empty())
                return;

            channel     = isSay ? "said out loud near the group" : "group chat";
            commandType = isSay ? CHAT_MSG_WHISPER : CHAT_MSG_PARTY;
        }

        const uint64_t speakerGuid = speaker->GetGUID().GetRawValue();
        const Clock::time_point now = Clock::now();
        auto last = g_lastRequest.find(speakerGuid);
        if (last != g_lastRequest.end() &&
            std::chrono::duration_cast<std::chrono::milliseconds>(now - last->second).count() < g_BotBuddy.minIntervalMs)
            return;
        g_lastRequest[speakerGuid] = now;

        BotBuddyRequest request;
        request.speakerGuid    = speakerGuid;
        request.chatType       = commandType;
        request.ungrouped      = ungrouped;
        request.message        = message;
        request.prompt         = BuildPrompt(speaker, targets, channel, ungrouped, message);
        request.targets        = std::move(targets);
        request.url            = g_BotBuddy.url;
        request.model          = g_BotBuddy.model;
        request.timeoutSeconds = g_BotBuddy.timeoutSeconds;
        request.numCtx         = g_BotBuddy.numCtx;

        if (!BotBuddyDispatch_Submit(std::move(request)) && g_BotBuddy.debug)
            LOG_INFO("module.botbuddy", "[Bot Buddy] Queue full; dropped '{}' from {}", message, speaker->GetName());
    }

    // Which of the request's bots a "bots" entry from the model refers to.
    std::vector<const BotBuddyTarget*> Select(const BotBuddyRequest& request, const nlohmann::json& bots)
    {
        std::vector<const BotBuddyTarget*> out;
        auto add = [&out](const BotBuddyTarget* t)
        {
            if (std::find(out.begin(), out.end(), t) == out.end())
                out.push_back(t);
        };

        if (!bots.is_array())
            return out;

        for (const auto& item : bots)
        {
            if (!item.is_string())
                continue;
            std::string who = Lower(item.get<std::string>());
            if (who.size() > 1 && who.back() == 's' && who != "dps")
                who.pop_back();   // "tanks" -> "tank", "mages" -> "mage"

            for (const BotBuddyTarget& t : request.targets)
            {
                if (who == "all" || who == "everyone" || who == Lower(t.name) ||
                    who == t.role || who == t.className ||
                    (who == "heal" && t.role == "healer") || (who == "damage" && t.role == "dps"))
                    add(&t);
            }
        }
        return out;
    }

    void Deliver(const BotBuddyCompletion& done)
    {
        const BotBuddyRequest& request = done.request;

        if (!done.ok)
        {
            LOG_WARN("module.botbuddy", "[Bot Buddy] {} (message: '{}')", done.response, request.message);
            return;
        }

        Player* speaker = ObjectAccessor::FindConnectedPlayer(ObjectGuid(request.speakerGuid));
        if (!speaker || !speaker->IsInWorld())
            return;

        const nlohmann::json parsed = nlohmann::json::parse(done.response, nullptr, false);
        if (parsed.is_discarded() || !parsed.contains("actions") || !parsed["actions"].is_array())
        {
            if (g_BotBuddy.debug)
                LOG_INFO("module.botbuddy", "[Bot Buddy] Unusable model output for '{}': {}",
                         request.message, done.response);
            return;
        }

        if (g_BotBuddy.debug)
            LOG_INFO("module.botbuddy", "[Bot Buddy] {}: '{}' -> {}", speaker->GetName(), request.message,
                     parsed["actions"].dump());

        uint32 executed = 0;
        std::string summary;

        for (const auto& action : parsed["actions"])
        {
            if (!action.is_object() || !action.contains("commands") || !action["commands"].is_array())
                continue;

            std::vector<std::string> commands;
            for (const auto& chosen : action["commands"])
            {
                if (!chosen.is_string())
                    continue;
                if (!BotBuddy_ResolveCommand(chosen.get<std::string>(), request.ungrouped, commands) &&
                    g_BotBuddy.debug)
                    LOG_INFO("module.botbuddy", "[Bot Buddy] Rejected command '{}' (not in the catalog)",
                             chosen.get<std::string>());
            }
            if (commands.empty())
                continue;

            const nlohmann::json bots = action.contains("bots") ? action["bots"] : nlohmann::json::array({ "all" });
            for (const BotBuddyTarget* target : Select(request, bots))
            {
                Player* bot = ObjectAccessor::FindConnectedPlayer(ObjectGuid(target->guid));
                PlayerbotAI* ai = (bot && bot->IsInWorld()) ? BotAI(bot) : nullptr;
                if (!ai)
                    continue;

                // The bot may have left the group while the model was thinking.
                if (!request.ungrouped && !(speaker->GetGroup() && bot->GetGroup() == speaker->GetGroup()))
                    continue;

                for (const std::string& command : commands)
                {
                    ai->HandleCommand(request.chatType, command, speaker);
                    ++executed;
                    summary += (summary.empty() ? "" : "; ") + target->name + ": " + command;
                }
            }
        }

        if (executed && g_BotBuddy.feedback)
            ChatHandler(speaker->GetSession()).SendSysMessage("Bot Buddy -> " + summary);
    }
}

class BotBuddyChatScript : public PlayerScript
{
public:
    BotBuddyChatScript() : PlayerScript("BotBuddyChatScript") { }

    bool OnPlayerCanUseChat(Player* player, uint32 type, uint32 lang, std::string& msg) override
    {
        if (type == CHAT_MSG_SAY || type == CHAT_MSG_YELL)
            Consider(player, type, lang, msg, nullptr);
        return true;
    }

    bool OnPlayerCanUseChat(Player* player, uint32 type, uint32 lang, std::string& msg, Player* receiver) override
    {
        if (receiver)
            Consider(player, type, lang, msg, receiver);
        return true;
    }

    bool OnPlayerCanUseChat(Player* player, uint32 type, uint32 lang, std::string& msg, Group* /*group*/) override
    {
        Consider(player, type, lang, msg, nullptr);
        return true;
    }

    void OnPlayerLogout(Player* player) override
    {
        if (player)
            g_lastRequest.erase(player->GetGUID().GetRawValue());
    }
};

class BotBuddyWorldScript : public WorldScript
{
public:
    BotBuddyWorldScript() : WorldScript("BotBuddyWorldScript") { }

    void OnAfterConfigLoad(bool /*reload*/) override
    {
        BotBuddy_LoadConfig();
    }

    void OnStartup() override
    {
        BotBuddyDispatch_Start();
    }

    void OnShutdown() override
    {
        BotBuddyDispatch_Stop();
    }

    void OnUpdate(uint32 /*diff*/) override
    {
        for (const BotBuddyCompletion& done : BotBuddyDispatch_Drain())
            Deliver(done);
    }
};

void Addmod_ollama_bot_buddyScripts()
{
    new BotBuddyWorldScript();
    new BotBuddyChatScript();
}
