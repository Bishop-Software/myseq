MySEQ is an EverQuest map overlay tool with two components:

Server (C++, Windows) — server/
- Attaches to a running EverQuest process and reads its memory
- Uses signature scanning (pattern matching in the EQ .exe) to locate key data structures: zone info, spawn lists, character info, items, target, world state
- Hosts a network socket that streams this live game data to connected clients
- Supports RIP-relative pointer resolution to handle game patches updating memory layouts

Client (C#/.NET WinForms) — client/
- Connects to the server over the network
- Renders a real-time map overlay showing NPCs, players, items, and other spawn data
- Full-featured GUI: map panning/zooming, spawn filtering, timers, alerts, options, docking panels

In short: it's a live EverQuest radar/map tool — the server reads the game's memory and the client draws an interactive map from that data. 
The signature-scanning system exists so the tool can be updated after EQ patches change memory offsets without needing a full rebuild.
