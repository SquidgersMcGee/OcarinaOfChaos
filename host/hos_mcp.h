#pragma once

#ifdef __cplusplus
extern "C" {
#endif

// Triforce.exe --mcp: an MCP server on stdin and stdout for the level editor's AI link. Returns the exit code
int hos_mcp_main(void);
int hos_watch_main(void);

#ifdef __cplusplus
}
#endif
