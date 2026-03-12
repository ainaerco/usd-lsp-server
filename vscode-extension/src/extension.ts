import * as fs from "fs";
import * as path from "path";
import * as vscode from "vscode";
import {
  LanguageClient,
  LanguageClientOptions,
  ServerOptions,
  TransportKind,
  State,
  Trace,
} from "vscode-languageclient/node";

const OUTPUT_CHANNEL_NAME = "USD LSP";

let client: LanguageClient | undefined;
let outputChannel: vscode.OutputChannel;

function log(msg: string): void {
  const line = `[${new Date().toISOString()}] ${msg}`;
  outputChannel.appendLine(line);
}

function getServerPath(): string {
  const config = vscode.workspace.getConfiguration("usd-lsp");
  let serverPath = config.get<string>("server.path") ?? "usd-lsp-server";
  if (serverPath === "usd-lsp-server" && vscode.workspace.workspaceFolders?.length) {
    const root = vscode.workspace.workspaceFolders[0].uri.fsPath;
    const isWindows = process.platform === "win32";
    const rel = isWindows
      ? path.join(root, "build", "src", "Release", "usd-lsp-server.exe")
      : path.join(root, "build", "usd-lsp-server");
    if (fs.existsSync(rel)) {
      serverPath = rel;
      log(`Using workspace server: ${serverPath}`);
    } else {
      log(`Workspace server not found at ${rel}, using: ${serverPath} (from PATH)`);
    }
  } else {
    log(`Server path: ${serverPath}`);
  }
  return serverPath;
}

function startClient(): void {
  const serverPath = getServerPath();
  const args = vscode.workspace.getConfiguration("usd-lsp").get<string[]>("server.args") ?? [];

  if (!fs.existsSync(serverPath) && !serverPath.includes("usd-lsp-server")) {
    log(`WARN: Server executable not found at "${serverPath}". Build the C++ server or set usd-lsp.server.path.`);
  }
  log(`Starting server: ${serverPath} ${args.join(" ")}`);

  const serverOptions: ServerOptions = {
    command: serverPath,
    args,
    transport: TransportKind.stdio,
  };

  const clientOptions: LanguageClientOptions = {
    documentSelector: [{ language: "usda" }],
    outputChannel,
    traceOutputChannel: outputChannel,
  };

  client = new LanguageClient(
    "usd-lsp",
    "USD Language Server",
    serverOptions,
    clientOptions
  );

  client.onDidChangeState((e) => {
    log(`Client state: ${e.oldState} -> ${e.newState}`);
    if (e.newState === State.Running) {
      applyTraceAndLogReady();
    }
  });

  client.start().then(
    () => { /* ready path handled in onDidChangeState(Running) */ },
    (err) => {
      log(`Server failed to start: ${err}`);
      outputChannel.show(true);
    }
  );
}

async function applyTraceAndLogReady(): Promise<void> {
  if (!client) return;
  try {
    log("Server reached Running.");
    const trace = vscode.workspace.getConfiguration("usd-lsp").get<string>("trace");
    const level = trace === "verbose" ? Trace.Verbose : trace === "messages" ? Trace.Messages : Trace.Off;
    await client.setTrace(level);
    log(`LSP trace set to: ${trace ?? "off"}. Open a .usda file to see requests (if verbose).`);
    if (trace === "verbose") {
      outputChannel.show(true);
    }
    log("Server ready. Editor > Semantic Highlighting must be enabled for colors.");
  } catch (err) {
    log(`Failed to set trace or log ready: ${err}`);
  }
}

async function stopClient(): Promise<void> {
  if (client) {
    await client.stop();
    client = undefined;
  }
}

export function activate(context: vscode.ExtensionContext): void {
  outputChannel = vscode.window.createOutputChannel(OUTPUT_CHANNEL_NAME);
  log("Extension activated (language: usda).");

  startClient();

  context.subscriptions.push(
    vscode.commands.registerCommand("usd-lsp.restartServer", async () => {
      if (!client) {
        log("No server running. Starting server.");
        startClient();
        return;
      }
      log("Restarting server...");
      try {
        await client.restart();
        log("Server restarted.");
      } catch (err) {
        log(`Restart failed: ${err}. Starting fresh.`);
        await stopClient();
        startClient();
      }
    })
  );
}

export function deactivate(): Thenable<void> | undefined {
  return stopClient();
}
