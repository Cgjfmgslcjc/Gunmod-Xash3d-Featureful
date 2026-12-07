#pragma once

// Gunmod Entity Tools' extra entity-inspection command.
// Returns true when the command was handled.
void GunmodEntTools_RegisterCVars();
bool GunmodEntTools_ClientCommand(edict_t* player);
