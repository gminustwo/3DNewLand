// Copyright 2026 3DNewLand
// Licensed under GPLv2 or any later version
// Refer to the license.txt file included.

// The settings' pages (menu_look.h): rows on the left, each a name and, on its right part, its value (yellow when it is
// not the default); the explanation of the row with the cursor (or under the mouse) on a card at the right. Choosing a
// row turns it on or off or takes its next value, left and right step it, a drag along a number's value sets it.
//
//   Rows::Begin("display", fresh);
//   Rows::Section("Picture");
//   changed |= Rows::Switch("V-Sync", &vsync, true, "...");
//   Rows::End();

#pragma once

#include <cstddef>
#include <string>
#include <imgui.h>

namespace NL::Rows {

/// A page's rows. `fresh`: it opened just now, its first row takes the cursor.
void Begin(const char* id, bool fresh);
void End();

void Section(const char* title);
/// On and off
bool Switch(const char* label, bool* value, bool standard, const char* explained);
/// One of `count` names; past the last comes the first
bool Choice(const char* label, int* value, const char* const* names, int count, int standard, const char* explained);
/// A number from `low` to `high` in steps, shown as `format` says (a double for a float's, an int for an int's)
bool Number(const char* label, float* value, float low, float high, float step, float standard, const char* format, const char* explained);
bool Number(const char* label, int* value, int low, int high, int step, int standard, const char* format, const char* explained);
/// Something to do; true when chosen
bool Action(const char* label, const std::string& value, const char* explained);
/// An item to turn on or off (a mod), or one of several (a log); true when chosen, and the caller changes it
bool Check(const char* label, bool on, const std::string& value, const char* explained);
bool Radio(const char* label, bool on, const std::string& value, const char* explained);
/// An item of a list with an order, `place` of `count` (0: no order): 2 chosen (on or off), -1 up, 1 down
int Item(const char* label, bool on, int place, int count, const char* explained);
/// Something to know, not to change
void Info(const char* label, const std::string& value, const char* explained);
/// A control and what it is bound to; `waiting`: for its new button. True when chosen.
bool Binding(const char* label, const std::string& value, bool waiting, const char* explained);
/// Text typed in place, `lines` high; `hint` while it is empty. True when it changed.
bool Text(const char* label, char* text, std::size_t size, const char* hint, const char* explained, int lines = 1, ImGuiInputTextFlags flags = 0);
/// How far something is: 0 to 1, below 0 unknown
void Progress(const char* label, float part, const std::string& value, const char* explained);

/// Two thin bars under the row above, as wide as its value: how far each goes and a mark on it (0 to 1), and from where on
/// it is colored as a lot
void Levels(const float level[2], const float mark[2], float lot);

/// Words among the rows: how something went
enum class Tone { Plain, Good, Bad, Warn };
void Words(const std::string& text, Tone tone = Tone::Plain);

/// The rows until the matching End are shown faded and don't change (their explanations still show)
void BeginDisabled(bool disabled = true);
void EndDisabled();
/// The rows after this belong to the one above: a step in (+1), back out (-1)
void Indent(int step);
/// A number is still being changed (a direction held, a drag): to be kept once it is let go
bool Holding();
/// Text is being typed, or something else takes the back button before the menu does
bool Busy();
void KeepBack();   ///< (this frame: something else of a page does)

/// For something of a page's own (the HUD's places): where it goes, how wide, and what to say of the part with the cursor
ImVec2 Place(float* width);
void Placed(float height);
void Explain(const char* name, const char* text, bool chosen, bool hovered);

} // namespace NL::Rows
