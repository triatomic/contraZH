#pragma once

// The fork's policy switches for the GenOnline client.

// 1 lets the client download and launch the GenOnline patcher, then quit, when the version check asks for an update
#define GENONLINE_FORK_SELF_UPDATE 0

// 1 sends the machine GUID, MAC address and volume serial at sign-in and lists the loaded modules for a module scan
#define GENONLINE_FORK_HW_FINGERPRINT 0

// 1 ignores the Options.ini texture filter, anisotropy and anti-aliasing as GenOnline does
#define GENONLINE_FORK_NO_TEXTURE_FILTER_OPTIONS 0

// 1 enables the Quickmatch button of the welcome screen
#define GENONLINE_FORK_QUICKMATCH 0

// 1 lets a plugin of settings.client.json be the anticheat, which needs an exe started through Easy Anti-Cheat
#define GENONLINE_FORK_PLUGIN_ANTICHEAT 0

// 1 follows data.include and data.exclude, which the official launcher writes for its own client into the shared settings.client.json
#define GENONLINE_FORK_LAUNCHER_DATA_LISTS 0
