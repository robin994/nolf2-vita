// ServerDir on the Vita: there is none.
//
// ServerDir.dll was the client of Sierra's WON/Titan servers (server lists,
// CD keys, the Internet game), whose service is gone and whose SDK is not in
// the sources. The Vita port is single player (docs/PORT_PLAN.md): the main
// menu disables both multiplayer entries, the single-player server never
// asks for a directory (CTO2GameServerShell::OnServerInitialized), and the
// client's CreateServerDir already handles NULL.
//
// Linked into CShell and Object, as ServerDir.lib was.

#include <windows.h>
#include "IServerDir.h"

IServerDirectory* Factory_Create_IServerDirectory_Titan(bool, ILTCSBase&, HMODULE)
{
	return NULL;
}
