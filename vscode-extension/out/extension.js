"use strict";
Object.defineProperty(exports, "__esModule", { value: true });
exports.activate = activate;
exports.deactivate = deactivate;
const fs = require("fs");
const path = require("path");
const vscode = require("vscode");
const node_1 = require("vscode-languageclient/node");
const OUTPUT_CHANNEL_NAME = "USD LSP";
let client;
let outputChannel;
function log(msg) {
    const line = `[${new Date().toISOString()}] ${msg}`;
    outputChannel.appendLine(line);
}
function getServerPath() {
    const config = vscode.workspace.getConfiguration("usd-lsp");
    let serverPath = config.get("server.path") ?? "usd-lsp-server";
    if (serverPath === "usd-lsp-server" && vscode.workspace.workspaceFolders?.length) {
        const root = vscode.workspace.workspaceFolders[0].uri.fsPath;
        const isWindows = process.platform === "win32";
        const rel = isWindows
            ? path.join(root, "build", "src", "Release", "usd-lsp-server.exe")
            : path.join(root, "build", "usd-lsp-server");
        if (fs.existsSync(rel)) {
            serverPath = rel;
            log(`Using workspace server: ${serverPath}`);
        }
        else {
            log(`Workspace server not found at ${rel}, using: ${serverPath} (from PATH)`);
        }
    }
    else {
        log(`Server path: ${serverPath}`);
    }
    return serverPath;
}
function startClient() {
    const serverPath = getServerPath();
    const args = vscode.workspace.getConfiguration("usd-lsp").get("server.args") ?? [];
    if (!fs.existsSync(serverPath) && !serverPath.includes("usd-lsp-server")) {
        log(`WARN: Server executable not found at "${serverPath}". Build the C++ server or set usd-lsp.server.path.`);
    }
    log(`Starting server: ${serverPath} ${args.join(" ")}`);
    const serverOptions = {
        command: serverPath,
        args,
        transport: node_1.TransportKind.stdio,
    };
    const clientOptions = {
        documentSelector: [{ language: "usda" }],
        outputChannel,
        traceOutputChannel: outputChannel,
    };
    client = new node_1.LanguageClient("usd-lsp", "USD Language Server", serverOptions, clientOptions);
    client.onDidChangeState((e) => {
        log(`Client state: ${e.oldState} -> ${e.newState}`);
        if (e.newState === node_1.State.Running) {
            applyTraceAndLogReady();
        }
    });
    client.start().then(() => { }, (err) => {
        log(`Server failed to start: ${err}`);
        outputChannel.show(true);
    });
}
async function applyTraceAndLogReady() {
    if (!client)
        return;
    try {
        log("Server reached Running.");
        const trace = vscode.workspace.getConfiguration("usd-lsp").get("trace");
        const level = trace === "verbose" ? node_1.Trace.Verbose : trace === "messages" ? node_1.Trace.Messages : node_1.Trace.Off;
        await client.setTrace(level);
        log(`LSP trace set to: ${trace ?? "off"}. Open a .usda file to see requests (if verbose).`);
        if (trace === "verbose") {
            outputChannel.show(true);
        }
        log("Server ready. Editor > Semantic Highlighting must be enabled for colors.");
    }
    catch (err) {
        log(`Failed to set trace or log ready: ${err}`);
    }
}
async function stopClient() {
    if (client) {
        await client.stop();
        client = undefined;
    }
}
function activate(context) {
    outputChannel = vscode.window.createOutputChannel(OUTPUT_CHANNEL_NAME);
    log("Extension activated (language: usda).");
    startClient();
    context.subscriptions.push(vscode.commands.registerCommand("usd-lsp.restartServer", async () => {
        if (!client) {
            log("No server running. Starting server.");
            startClient();
            return;
        }
        log("Restarting server...");
        try {
            await client.restart();
            log("Server restarted.");
        }
        catch (err) {
            log(`Restart failed: ${err}. Starting fresh.`);
            await stopClient();
            startClient();
        }
    }));
}
function deactivate() {
    return stopClient();
}
//# sourceMappingURL=extension.js.map