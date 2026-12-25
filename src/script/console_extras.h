#pragma once
#include <string>
class TorqueScript;
// console.cc expandEscape with T2's colour codes.
std::string consoleExpandEscape(const std::string& text);
// A "$name" or "$name[index]" global as it can stand in a script file, its
// index quoted and escaped; empty when the name cannot be written as script.
std::string consoleVariableSource(const std::string& name);
// Where a script's file goes: `logical` below the output folder's active mod,
// whose folder is made if needed. Empty when the path would leave it.
std::string scriptOutputPath(std::string logical);
// Registers the retail console functions kept in console_extras.cpp.
void registerConsoleExtras(TorqueScript& ts);
