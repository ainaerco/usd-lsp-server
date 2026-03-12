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

/** Normalize file URI so VS Code opens the file correctly (avoids workspace + path concatenation). */
function normalizeFileUri(uri: string, logDebug?: (msg: string) => void): string {
  try {
    if (logDebug) logDebug(`uri (raw): ${uri}`);
    const u = vscode.Uri.parse(uri);
    if (u.scheme === "file" && u.fsPath) {
      const out = vscode.Uri.file(u.fsPath).toString();
      if (logDebug) logDebug(`uri (normalized): ${out} fsPath: ${u.fsPath}`);
      return out;
    }
  } catch (e) {
    if (logDebug) logDebug(`uri parse error: ${e}`);
  }
  return uri;
}

/**
 * If the LSP client concatenated a workspace root with an absolute path (same or different workspace),
 * return the actual file path (strip the wrongly prepended prefix).
 */
function unduplicateWorkspacePath(filePath: string): string {
  const sep = path.sep;
  const pathNorm = filePath.replace(/\//g, sep);
  const pathLower = pathNorm.toLowerCase();
  const isWindows = process.platform === "win32";

  for (const folder of vscode.workspace.workspaceFolders ?? []) {
    const root = folder.uri.fsPath.replace(/\//g, sep);
    const rootLower = root.toLowerCase();
    if (rootLower.length === 0) continue;
    const rootWithSep = rootLower.endsWith(sep) ? rootLower : rootLower + sep;
    if (!pathLower.startsWith(rootWithSep)) continue;

    const afterFirst = pathNorm.slice(rootWithSep.length);

    if (isWindows && /^[a-zA-Z]:[/\\]/.test(afterFirst)) {
      return afterFirst;
    }
    if (pathLower.slice(rootWithSep.length).startsWith(rootLower)) {
      const rest = pathNorm.slice(rootWithSep.length + root.length);
      const restTrimmed = rest.replace(/^[/\\]+/, "");
      return root.replace(/[/\\]+$/, "") + sep + restTrimmed;
    }
  }
  return filePath;
}

/** Convert a link target to a file Uri so the editor opens the correct path (avoids workspace + path duplication on Windows). */
function linkTargetToFileUri(target: vscode.Uri, logDebug?: (msg: string) => void): vscode.Uri {
  try {
    let raw = "toString" in target ? target.toString() : String(target);
    if (logDebug) logDebug(`documentLink target (raw): ${raw}`);
    raw = raw.replace(/%3A/gi, ":").replace(/%2F/gi, "/");
    const u = vscode.Uri.parse(raw);
    if (u.scheme === "file" && u.fsPath) {
      const corrected = unduplicateWorkspacePath(u.fsPath);
      const out = vscode.Uri.file(corrected);
      if (logDebug) logDebug(`documentLink target (normalized fsPath): ${out.fsPath}`);
      return out;
    }
  } catch (e) {
    if (logDebug) logDebug(`documentLink target parse error: ${e}`);
  }
  return target;
}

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

  const trace = vscode.workspace.getConfiguration("usd-lsp").get<string>("trace");
  const logUriDebug = trace === "verbose" ? (msg: string) => log(msg) : undefined;

  const clientOptions: LanguageClientOptions = {
    documentSelector: [{ language: "usda" }],
    outputChannel,
    traceOutputChannel: outputChannel,
    middleware: {
      provideDefinition: (document, position, token, next) => {
        const thenable = next(document, position, token);
        return Promise.resolve(thenable).then(
          (result: vscode.Location | vscode.Location[] | vscode.LocationLink[] | null | undefined) => {
            if (result == null) return result;
            if (logUriDebug) logUriDebug("[definition] normalizing result URIs");
            if (Array.isArray(result)) {
              const normalized = result.map((item: vscode.Location | vscode.LocationLink) => {
                if ("targetUri" in item) {
                  const str = normalizeFileUri(item.targetUri.toString(), logUriDebug);
                  return { ...item, targetUri: vscode.Uri.parse(str) } as vscode.LocationLink;
                }
                const str = normalizeFileUri(item.uri.toString(), logUriDebug);
                return new vscode.Location(vscode.Uri.parse(str), item.range);
              });
              return normalized as vscode.LocationLink[];
            }
            const str = normalizeFileUri(result.uri.toString(), logUriDebug);
            return new vscode.Location(vscode.Uri.parse(str), result.range);
          }
        ) as Thenable<vscode.Location | vscode.LocationLink[] | null | undefined>;
      },
      provideReferences: (document, position, context, token, next) => {
        const thenable = next(document, position, context, token);
        return Promise.resolve(thenable).then(
          (result: vscode.Location[] | null | undefined) => {
            if (result == null || !Array.isArray(result)) return result;
            if (logUriDebug) logUriDebug("[references] normalizing result URIs");
            return result.map((item) => {
              const str = normalizeFileUri(item.uri.toString(), logUriDebug);
              return new vscode.Location(vscode.Uri.parse(str), item.range);
            });
          }
        );
      },
      provideDocumentLinks: (document, token, next) => {
        const thenable = next(document, token);
        return Promise.resolve(thenable).then(
          (links: vscode.DocumentLink[] | null | undefined) => {
            if (links == null || !Array.isArray(links)) return links;
            if (logUriDebug) logUriDebug(`[documentLink] got ${links.length} link(s)`);
            return links.map((link) => {
              if (link.target == null) return link;
              const targetUri = linkTargetToFileUri(link.target, logUriDebug);
              return new vscode.DocumentLink(link.range, targetUri);
            });
          }
        );
      },
    },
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
