#pragma once

#include <string>
#include <vector>

// The vocabulary the language model may choose from. Each entry is shown to
// the model as "text => meaning"; whatever it picks is validated against this
// table and expanded into real Playerbots chat commands. Nothing the model
// writes reaches a bot unless it matches an entry here.

// The catalog as prompt text. `ungroupedOnly` limits it to what a bot outside
// the speaker's group will accept.
std::string BotBuddy_CatalogText(bool ungroupedOnly);

// Validate one command chosen by the model. On success fills `out` with the
// Playerbots commands to run, in order.
bool BotBuddy_ResolveCommand(const std::string& chosen, bool ungroupedOnly,
                             std::vector<std::string>& out);

// True when the raw chat line is already a Playerbots command, which the
// Playerbots module handles by itself.
bool BotBuddy_IsNativeCommand(const std::string& message);
