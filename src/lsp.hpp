#pragma once

#include <string>

/**
 * Run the LSP stdio loop: read Content-Length-delimited JSON-RPC messages,
 * dispatch to handlers, write responses. Does not return until stdin is closed.
 */
void runLspStdio();
