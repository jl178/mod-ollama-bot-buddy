#include "BotBuddyCatalog.h"
#include "BotBuddyConfig.h"

#include <algorithm>
#include <cctype>

namespace
{
    enum class Arg { None, Free, Choice };

    struct Entry
    {
        const char*              text;      // what the model sees and returns
        const char*              meaning;
        std::vector<std::string> expands;   // real commands; empty = `text` itself
        Arg                      arg;
        std::vector<std::string> choices;   // for Arg::Choice
        bool                     ungrouped; // usable on a bot outside the group
    };

    const std::vector<Entry>& Catalog()
    {
        static const std::vector<Entry> entries = {
            { "follow", "follow me, come with me, come here, get over here, let's go, move out", {}, Arg::None, {}, false },
            { "stay", "stay where you are, wait here", {}, Arg::None, {}, false },
            { "flee", "drop everything and run to me", {}, Arg::None, {}, false },
            { "runaway", "run away from the enemies", {}, Arg::None, {}, false },
            { "attack", "attack or kill my current target (everyone, unless someone is named)", {}, Arg::None, {}, false },
            { "tank attack", "tanks only: attack my current target", {}, Arg::None, {}, false },
            { "pull", "pull my current target", {}, Arg::None, {}, false },
            { "max dps", "go all out, burn, use cooldowns", {}, Arg::None, {}, false },
            { "stop fighting", "STOP attacking, hold fire, do not attack anything", { "co +passive", "nc +passive" }, Arg::None, {}, false },
            { "fight again", "resume attacking after a stop fighting order", { "co -passive", "nc -passive" }, Arg::None, {}, false },
            { "start grinding", "go off and kill mobs around here on your own, farm", { "nc +grind" }, Arg::None, {}, false },
            { "stop grinding", "stop farming mobs on your own", { "nc -grind" }, Arg::None, {}, false },
            { "be tank", "switch your role to tanking", { "co +tank", "co -dps" }, Arg::None, {}, false },
            { "be dps", "switch your role to damage dealing", { "co +dps", "co -tank" }, Arg::None, {}, false },
            { "be healer", "switch your role to healing", { "co +heal" }, Arg::None, {}, false },
            { "use aoe", "use area attacks", { "co +aoe" }, Arg::None, {}, false },
            { "no aoe", "single target only, no area attacks", { "co -aoe" }, Arg::None, {}, false },
            { "release", "release your spirit after dying", {}, Arg::None, {}, false },
            { "revive", "resurrect at the spirit healer", {}, Arg::None, {}, false },
            { "summon", "teleport to me (only when the speaker says summon or teleport)", {}, Arg::None, {}, false },
            { "leave", "leave my group for good (only when explicitly told to leave or disband)", {}, Arg::None, {}, false },
            { "invite", "group up with me, party up, join me, want to group, invite me", {}, Arg::None, {}, true },
            { "lfg", "join me for a dungeon or group (asks to be invited by role)", {}, Arg::None, {}, true },
            { "add all loot", "loot the corpses and objects around", {}, Arg::None, {}, false },
            { "rebuff", "reapply buffs", {}, Arg::None, {}, false },
            { "drink", "sit and drink to restore mana", {}, Arg::None, {}, false },
            { "eat", "sit and eat to restore health", {}, Arg::None, {}, false },
            { "autogear", "equip the best gear you can get for your level", {}, Arg::None, {}, false },
            { "equip upgrade", "equip any upgrades from your bags", {}, Arg::None, {}, false },
            { "maintenance", "repair, learn new spells, restock supplies", {}, Arg::None, {}, false },
            { "repair", "repair your gear", {}, Arg::None, {}, false },
            { "trainer", "learn new spells from the trainer I am targeting", {}, Arg::None, {}, false },
            { "talents", "tell me your talent spec", {}, Arg::None, {}, false },
            { "stats", "tell me your gold, bag space, durability and xp", {}, Arg::None, {}, false },
            { "quests", "tell me your quest log", {}, Arg::None, {}, false },
            { "who", "tell me your level, class, spec and where you are", {}, Arg::None, {}, true },
            { "target", "tell me what you are targeting or fighting", {}, Arg::None, {}, false },
            { "attackers", "tell me what is attacking us", {}, Arg::None, {}, false },
            { "accept *", "accept every quest from the npc I am targeting", {}, Arg::None, {}, false },
            { "talk", "talk to the npc I am targeting (turn in and pick up quests)", {}, Arg::None, {}, false },
            { "home", "set your hearthstone at the innkeeper I am targeting", {}, Arg::None, {}, false },
            { "ready", "answer the ready check", {}, Arg::None, {}, false },
            { "roll", "roll the dice", {}, Arg::None, {}, false },
            { "give leader", "make me the group leader", {}, Arg::None, {}, false },
            { "reset botAI", "reset yourself to default behaviour", {}, Arg::None, {}, false },
            { "cast <spell name>", "cast the named spell on my target", {}, Arg::Free, {}, false },
            { "u <item name>", "use the named item", {}, Arg::Free, {}, false },
            { "e <item name>", "equip the named item", {}, Arg::Free, {}, false },
            { "emote <name>", "do an emote: dance, wave, cheer, sit, bow, laugh, cry, kneel, sleep, salute", {}, Arg::Choice,
              { "dance", "wave", "cheer", "sit", "bow", "laugh", "cry", "kneel", "sleep", "salute", "flex", "roar", "point", "shy", "kiss", "applaud" }, false },
            { "rti <icon>", "attack the target marked with icon: skull, cross, star, circle, diamond, triangle, moon, square", {}, Arg::Choice,
              { "skull", "cross", "star", "circle", "diamond", "triangle", "moon", "square" }, false },
            { "formation <name>", "change formation: near, melee, line, circle, arrow, queue, chaos, far", {}, Arg::Choice,
              { "near", "melee", "line", "circle", "arrow", "queue", "chaos", "far" }, false },
            { "stance <name>", "where to stand in fights: near, tank, turnback, behind", {}, Arg::Choice,
              { "near", "tank", "turnback", "behind" }, false },
            { "pet <mode>", "set pet mode: aggressive, defensive, passive", {}, Arg::Choice,
              { "aggressive", "defensive", "passive" }, false },
            { "pet attack", "send your pet at my target", {}, Arg::None, {}, false },
            { "focus heal +<player name>", "healers: prioritise healing the named player", {}, Arg::Free, {}, false },
            { "focus heal none", "healers: stop prioritising anyone", {}, Arg::None, {}, false },
            { "flag pvp on", "turn pvp flag on", {}, Arg::None, {}, false },
            { "flag pvp off", "turn pvp flag off", {}, Arg::None, {}, false },
        };
        return entries;
    }

    std::string Lower(std::string s)
    {
        std::transform(s.begin(), s.end(), s.begin(),
                       [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
        return s;
    }

    std::string Trim(const std::string& s)
    {
        const auto first = s.find_first_not_of(" \t\r\n");
        if (first == std::string::npos)
            return "";
        const auto last = s.find_last_not_of(" \t\r\n");
        return s.substr(first, last - first + 1);
    }

    bool Blocked(const Entry& e)
    {
        const std::string key = Lower(e.text);
        for (const std::string& blocked : g_BotBuddy.blockedCommands)
            if (key == blocked || key.rfind(blocked + " ", 0) == 0)
                return true;
        return false;
    }

    // The fixed part of an entry, before any "<placeholder>".
    std::string Prefix(const Entry& e)
    {
        const std::string text = e.text;
        const auto pos = text.find('<');
        return pos == std::string::npos ? text : text.substr(0, pos);
    }

    bool SafeArgument(const std::string& arg)
    {
        if (arg.empty() || arg.size() > 40)
            return false;
        for (unsigned char ch : arg)
            if (!(std::isalnum(ch) || ch == ' ' || ch == '\'' || ch == '-' || ch == ':'))
                return false;
        return true;
    }
}

std::string BotBuddy_CatalogText(bool ungroupedOnly)
{
    std::string out;
    for (const Entry& e : Catalog())
    {
        if ((ungroupedOnly && !e.ungrouped) || Blocked(e))
            continue;
        out += e.text;
        out += "  =>  ";
        out += e.meaning;
        out += "\n";
    }
    return out;
}

bool BotBuddy_ResolveCommand(const std::string& chosenRaw, bool ungroupedOnly,
                             std::vector<std::string>& out)
{
    const std::string chosen = Trim(chosenRaw);
    const std::string lower  = Lower(chosen);
    if (lower.empty())
        return false;

    for (const Entry& e : Catalog())
    {
        if ((ungroupedOnly && !e.ungrouped) || Blocked(e))
            continue;

        if (e.arg == Arg::None)
        {
            if (lower != Lower(e.text))
                continue;
            if (e.expands.empty())
                out.push_back(e.text);
            else
                out.insert(out.end(), e.expands.begin(), e.expands.end());
            return true;
        }

        const std::string prefix = Prefix(e);
        if (lower.size() <= prefix.size() || lower.compare(0, prefix.size(), Lower(prefix)) != 0)
            continue;

        // Keep the argument's original case: spell and item names are
        // matched by Playerbots as typed.
        const std::string arg = Trim(chosen.substr(prefix.size()));
        if (!SafeArgument(arg))
            return false;

        if (e.arg == Arg::Choice &&
            std::find(e.choices.begin(), e.choices.end(), Lower(arg)) == e.choices.end())
            continue;   // e.g. "pet attack" is its own entry, not "pet <mode>"

        out.push_back(prefix + (e.arg == Arg::Choice ? Lower(arg) : arg));
        return true;
    }

    return false;
}

bool BotBuddy_IsNativeCommand(const std::string& message)
{
    const std::string lower = Lower(Trim(message));
    if (lower.empty())
        return false;

    // Strategy and short-form commands people type by hand.
    static const std::vector<std::string> prefixes = {
        "co ", "nc ", "de ", "react ", "u ", "e ", "ue ", "s ", "b ", "t ", "nt ", "q ", "c ", "ll ", "ss ",
        "cast ", "castnc ", "rti ", "rtsc ", "go ", "do ", "spells", "talents ", "glyph", "outfit ", "trainer ",
        "formation ", "stance ", "position ", "range ", "debug ", "cs ", "ra ", "wts ", "sendmail ", "mail ",
        "bank ", "gb ", "gbank ", "craft ", "accept ", "drop ", "share ", "emote ", "pet ", "focus heal ", "flag " };
    for (const std::string& p : prefixes)
        if (lower.rfind(p, 0) == 0)
            return true;

    for (const Entry& e : Catalog())
    {
        if (e.arg != Arg::None)
            continue;
        if (e.expands.empty() && lower == Lower(e.text))
            return true;
    }

    static const std::vector<std::string> bare = {
        "help", "items", "inventory", "inv", "spells", "los", "aura", "log", "rep", "reputation",
        "taxi", "teleport", "wipe", "disperse", "calc", "glyphs", "tame", "buff", "chat", "destroy" };
    return std::find(bare.begin(), bare.end(), lower) != bare.end();
}
