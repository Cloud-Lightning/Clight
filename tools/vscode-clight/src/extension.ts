import * as fs from "fs";
import * as path from "path";
import * as vscode from "vscode";

type Platform = "stm32" | "hpm" | "esp32";

const platforms: Platform[] = ["stm32", "hpm", "esp32"];

let statusItem: vscode.StatusBarItem | undefined;
let treeProvider: ClightTreeProvider | undefined;

export function activate(context: vscode.ExtensionContext): void {
    statusItem = vscode.window.createStatusBarItem(vscode.StatusBarAlignment.Left, 100);
    statusItem.command = "clight.selectPlatform";
    context.subscriptions.push(statusItem);
    updateStatusBar();

    treeProvider = new ClightTreeProvider();
    context.subscriptions.push(vscode.window.registerTreeDataProvider("clight.actions", treeProvider));

    context.subscriptions.push(
        register("clight.openView", openClightView),
        register("clight.selectPlatform", selectPlatform),
        register("clight.generateApi", () => generateApi()),
        register("clight.configureBuild", () => configureBuild()),
        register("clight.build", () => build()),
        register("clight.configureAndBuild", () => configureAndBuild()),
        register("clight.flash", () => flash()),
        register("clight.openBoardConfig", () => openBoardConfig()),
        register("clight.openPlatformCMake", () => openPlatformCMake()),
        register("clight.openPlatformMain", () => openPlatformMain()),
        register("clight.ensureAppLayer", () => ensureAppLayer()),
        register("clight.openEsp32Terminal", () => openEsp32Terminal()),
        register("clight.buildEsp32UsbDevice", () => build("esp32", { tinyUsbDevice: true })),
        register("clight.buildEsp32UsbHost", () => build("esp32", { tinyUsbHost: true })),
        register("clight.refreshView", () => treeProvider?.refresh()),
    );
}

export function deactivate(): void {
    statusItem?.dispose();
}

class ClightTreeProvider implements vscode.TreeDataProvider<ClightItem> {
    private readonly changed = new vscode.EventEmitter<ClightItem | undefined | void>();
    readonly onDidChangeTreeData = this.changed.event;

    refresh(): void {
        updateStatusBar();
        this.changed.fire();
    }

    getTreeItem(element: ClightItem): vscode.TreeItem {
        return element;
    }

    getChildren(element?: ClightItem): Thenable<ClightItem[]> {
        if (element) {
            return Promise.resolve([]);
        }

        const platform = getPlatform().toUpperCase();
        const items = [
            new ClightItem(`Platform: ${platform}`, "select", "clight.selectPlatform", "symbol-enum"),
            new ClightItem("Generate API", undefined, "clight.generateApi", "sync"),
            new ClightItem("Open Board Config", undefined, "clight.openBoardConfig", "settings-gear"),
            new ClightItem("Open App Main", undefined, "clight.openPlatformMain", "file-code"),
            new ClightItem("Open App CMake", undefined, "clight.openPlatformCMake", "tools"),
            new ClightItem("Ensure App Layer", undefined, "clight.ensureAppLayer", "new-folder"),
            new ClightItem("Configure + Build", undefined, "clight.configureAndBuild", "run-all"),
            new ClightItem("Build", undefined, "clight.build", "debug-start"),
            new ClightItem("Flash", undefined, "clight.flash", "rocket"),
        ];

        if (getPlatform() === "esp32") {
            items.push(
                new ClightItem("Open ESP-IDF Terminal", undefined, "clight.openEsp32Terminal", "terminal"),
                new ClightItem("Build TinyUSB Device", undefined, "clight.buildEsp32UsbDevice", "device-mobile"),
                new ClightItem("Build TinyUSB Host", undefined, "clight.buildEsp32UsbHost", "plug"),
            );
        }

        return Promise.resolve(items);
    }
}

class ClightItem extends vscode.TreeItem {
    constructor(label: string, description: string | undefined, commandId: string, iconId: string) {
        super(label, vscode.TreeItemCollapsibleState.None);
        this.description = description;
        this.command = {
            command: commandId,
            title: label,
        };
        this.iconPath = new vscode.ThemeIcon(iconId);
    }
}

async function openClightView(): Promise<void> {
    await vscode.commands.executeCommand("workbench.view.extension.clight");
    treeProvider?.refresh();
}

function register(command: string, handler: () => Promise<void> | void): vscode.Disposable {
    return vscode.commands.registerCommand(command, async () => {
        try {
            await handler();
        } catch (error) {
            const message = error instanceof Error ? error.message : String(error);
            vscode.window.showErrorMessage(`Clight: ${message}`);
        }
    });
}

async function selectPlatform(): Promise<void> {
    const current = getPlatform();
    const selected = await vscode.window.showQuickPick(
        platforms.map((platform) => ({
            label: platform.toUpperCase(),
            description: platform === current ? "current" : undefined,
            platform,
        })),
        { placeHolder: "Select active Clight platform" },
    );

    if (!selected) {
        return;
    }

    await getConfig().update("platform", selected.platform, vscode.ConfigurationTarget.Workspace);
    updateStatusBar();
    treeProvider?.refresh();
    vscode.window.showInformationMessage(`Clight platform: ${selected.platform}`);
}

function updateStatusBar(): void {
    if (!statusItem) {
        return;
    }
    statusItem.text = `Clight: ${getPlatform().toUpperCase()}`;
    statusItem.tooltip = "Select Clight target platform";
    statusItem.show();
}

async function generateApi(platform = getPlatform()): Promise<void> {
    const clightRoot = getClightRoot();
    const script = path.join(clightRoot, "tools", "clight_codegen", "generate_cpp_api.py");
    const config = path.join(clightRoot, "config", "clight", `${platform}.yaml`);

    assertFile(script, "Clight API generator was not found");
    assertFile(config, `Clight ${platform} API config was not found`);

    const command = psCommand(getStringConfig("pythonPath", "python"), [
        script,
        "--config",
        config,
        "--out-root",
        clightRoot,
    ]);
    runPowerShell(`Clight API ${platform}`, getWorkspaceRoot(), command);
}

async function configureAndBuild(platform = getPlatform()): Promise<void> {
    if (platform === "esp32") {
        await build(platform);
        return;
    }

    const command = `${cmakeConfigureCommand(platform)}; if ($LASTEXITCODE -eq 0) { ${cmakeBuildCommand(platform)} }`;
    runPowerShell(`Clight Configure+Build ${platform}`, getWorkspaceRoot(), command);
}

async function configureBuild(platform = getPlatform()): Promise<void> {
    if (platform === "esp32") {
        runEspIdf("Clight ESP32 Configure", ["reconfigure"], {});
        return;
    }

    runPowerShell(`Clight Configure ${platform}`, getWorkspaceRoot(), cmakeConfigureCommand(platform));
}

async function build(
    platform = getPlatform(),
    options: { tinyUsbDevice?: boolean; tinyUsbHost?: boolean } = {},
): Promise<void> {
    if (platform === "esp32") {
        runEspIdf("Clight ESP32 Build", ["build"], options);
        return;
    }

    runPowerShell(`Clight Build ${platform}`, getWorkspaceRoot(), cmakeBuildCommand(platform));
}

function cmakeConfigureCommand(platform: Exclude<Platform, "esp32">): string {
    const sourceDir = platform === "hpm"
        ? path.join(getWorkspaceRoot(), "app")
        : getWorkspaceRoot();
    const buildDir = getBuildDir(platform);
    assertDirectory(sourceDir, `${platform.toUpperCase()} project source directory was not found`);

    const extraArgs = getStringArrayConfig(`${platform}.configureArgs`);
    return psCommand(getStringConfig("cmakePath", "cmake"), [
        "-S",
        sourceDir,
        "-B",
        buildDir,
        ...extraArgs,
    ]);
}

function cmakeBuildCommand(platform: Exclude<Platform, "esp32">): string {
    const buildDir = getBuildDir(platform);
    assertDirectory(path.dirname(buildDir), "Build root directory was not found");

    return psCommand(getStringConfig("cmakePath", "cmake"), [
        "--build",
        buildDir,
        "--config",
        "Debug",
        "--target",
        "all",
        "--",
    ]);
}

async function flash(platform = getPlatform()): Promise<void> {
    if (platform === "esp32") {
        const configured = getStringConfig("esp32.flashCommand", "");
        if (configured.trim().length > 0) {
            runPowerShell("Clight ESP32 Flash", getWorkspaceRoot(), expandVars(configured));
        } else {
            runEspIdf("Clight ESP32 Flash", ["flash"], {});
        }
        return;
    }

    const configured = getStringConfig(`${platform}.flashCommand`, "");
    if (configured.trim().length === 0) {
        vscode.window.showWarningMessage(
            `No ${platform.toUpperCase()} flash command configured. Set clight.${platform}.flashCommand first.`,
        );
        return;
    }

    runPowerShell(`Clight Flash ${platform}`, getWorkspaceRoot(), expandVars(configured));
}

async function openBoardConfig(platform = getPlatform()): Promise<void> {
    await openFile(path.join(getClightRoot(), "bsp", "chip", platform, "board_config.h"));
}

async function openPlatformCMake(platform = getPlatform()): Promise<void> {
    const cmake = platform === "esp32"
        ? path.join(getWorkspaceRoot(), "main", "CMakeLists.txt")
        : platform === "hpm"
            ? path.join(getWorkspaceRoot(), "app", "CMakeLists.txt")
            : path.join(getWorkspaceRoot(), "CMakeLists.txt");
    await openFile(cmake);
}

async function openPlatformMain(platform = getPlatform()): Promise<void> {
    const mainPath = platform === "esp32"
        ? path.join(getWorkspaceRoot(), "main", "main.cpp")
        : platform === "hpm"
            ? path.join(getWorkspaceRoot(), "app", "src", "main.cpp")
            : path.join(getWorkspaceRoot(), "app", "AppMain.cpp");
    await openFile(mainPath);
}

async function openEsp32Terminal(): Promise<void> {
    const cwd = getWorkspaceRoot();
    assertDirectory(cwd, "Clight ESP32 platform directory was not found");
    const terminal = createPowerShellTerminal("Clight ESP-IDF", cwd);
    terminal.show();

    const env = espIdfEnvPrefix();
    if (env.length > 0) {
        terminal.sendText(env);
    }
    terminal.sendText("Write-Host 'ESP32 terminal ready. Example: idf.py -B build_clight_verify build'");
}

function runEspIdf(
    terminalName: string,
    actionArgs: string[],
    options: { tinyUsbDevice?: boolean; tinyUsbHost?: boolean },
): void {
    const cwd = getWorkspaceRoot();
    assertDirectory(cwd, "ESP-IDF project directory was not found");

    const buildDir = getEsp32BuildDir();
    const cmakeDefines: string[] = [];
    if (options.tinyUsbDevice) {
        cmakeDefines.push("-DESP32_ENABLE_TINYUSB_DEVICE=ON");
    }
    if (options.tinyUsbHost) {
        cmakeDefines.push("-DESP32_ENABLE_TINYUSB_HOST=ON");
    }

    const args = ["-B", buildDir, ...cmakeDefines, ...actionArgs];
    const command = `${espIdfEnvPrefix()}${espIdfCommand(args)}`;
    runPowerShell(terminalName, cwd, command);
}

async function ensureAppLayer(platform = getPlatform()): Promise<void> {
    const workspace = getWorkspaceRoot();
    copyAppTemplate(platform, workspace);
    vscode.window.showInformationMessage(`Clight ${platform.toUpperCase()} app layer checked from templates.`);
}

function espIdfCommand(args: string[]): string {
    const idfPath = getStringConfig("esp32.idfPath", "");
    const pythonPath = getStringConfig("esp32.pythonPath", "");

    if (idfPath.trim().length > 0 && pythonPath.trim().length > 0) {
        return psCommand(pythonPath, [path.join(idfPath, "tools", "idf.py"), ...args]);
    }

    return psCommand("idf.py", args);
}

function espIdfEnvPrefix(): string {
    const statements: string[] = [];

    const idfPath = getStringConfig("esp32.idfPath", "");
    if (idfPath.trim().length > 0) {
        statements.push(`$env:IDF_PATH=${psQuote(expandVars(idfPath))}`);
    }

    const pythonEnv = getStringConfig("esp32.pythonEnvPath", "");
    if (pythonEnv.trim().length > 0) {
        statements.push(`$env:IDF_PYTHON_ENV_PATH=${psQuote(expandVars(pythonEnv))}`);
    }

    const romElfDir = getStringConfig("esp32.romElfDir", "");
    if (romElfDir.trim().length > 0) {
        statements.push(`$env:ESP_ROM_ELF_DIR=${psQuote(expandVars(romElfDir))}`);
    }

    const pathEntries = getStringArrayConfig("esp32.extraPath").map(expandVars).filter((entry) => entry.length > 0);
    if (pathEntries.length > 0) {
        statements.push(`$env:PATH=${psQuote(pathEntries.join(";") + ";")} + $env:PATH`);
    }

    return statements.length > 0 ? `${statements.join("; ")}; ` : "";
}

function getPlatform(): Platform {
    const platform = getStringConfig("platform", "stm32").toLowerCase();
    return platforms.includes(platform as Platform) ? platform as Platform : "stm32";
}

function getBuildDir(platform: Platform): string {
    if (platform === "esp32") {
        return getEsp32BuildDir();
    }
    return resolveWorkspacePath(getStringConfig(`${platform}.buildDir`, ""));
}

function getEsp32BuildDir(): string {
    const configured = getStringConfig("esp32.buildDir", "build_clight_verify");
    const expanded = expandVars(configured);
    return path.isAbsolute(expanded) ? expanded : expanded.replaceAll("\\", "/");
}

function getClightRoot(): string {
    return resolveWorkspacePath(getStringConfig("root", "Clight"));
}

function getWorkspaceRoot(): string {
    const folder = vscode.workspace.workspaceFolders?.[0]?.uri.fsPath;
    if (!folder) {
        throw new Error("Open a workspace folder before using Clight commands.");
    }
    return folder;
}

function resolveWorkspacePath(value: string): string {
    const expanded = expandVars(value);
    return path.isAbsolute(expanded) ? expanded : path.join(getWorkspaceRoot(), expanded);
}

function expandVars(value: string): string {
    const workspace = vscode.workspace.workspaceFolders?.[0]?.uri.fsPath ?? "";
    const clightRoot = workspace ? path.join(workspace, getStringConfig("root", "Clight")) : "";
    return value
        .replaceAll("${workspaceFolder}", workspace)
        .replaceAll("${clightRoot}", clightRoot);
}

function getConfig(): vscode.WorkspaceConfiguration {
    return vscode.workspace.getConfiguration("clight");
}

function getStringConfig(key: string, fallback: string): string {
    return getConfig().get<string>(key, fallback);
}

function getStringArrayConfig(key: string): string[] {
    return getConfig().get<string[]>(key, []);
}

async function openFile(filePath: string): Promise<void> {
    assertFile(filePath, `File was not found: ${filePath}`);
    const document = await vscode.workspace.openTextDocument(vscode.Uri.file(filePath));
    await vscode.window.showTextDocument(document);
}

function runPowerShell(name: string, cwd: string, command: string): void {
    const terminal = createPowerShellTerminal(name, cwd);
    terminal.show();
    terminal.sendText(command);
}

function createPowerShellTerminal(name: string, cwd: string): vscode.Terminal {
    if (process.platform !== "win32") {
        return vscode.window.createTerminal({ name, cwd });
    }

    return vscode.window.createTerminal({
        name,
        cwd,
        shellPath: "powershell.exe",
        shellArgs: ["-NoExit", "-ExecutionPolicy", "Bypass"],
    });
}

function psCommand(executable: string, args: string[]): string {
    return `& ${psQuote(expandVars(executable))} ${args.map((arg) => psQuote(expandVars(arg))).join(" ")}`;
}

function psQuote(value: string): string {
    return `'${value.replaceAll("'", "''")}'`;
}

function assertFile(filePath: string, message: string): void {
    if (!fs.existsSync(filePath) || !fs.statSync(filePath).isFile()) {
        throw new Error(message);
    }
}

function assertDirectory(directory: string, message: string): void {
    if (!fs.existsSync(directory) || !fs.statSync(directory).isDirectory()) {
        throw new Error(message);
    }
}

function copyAppTemplate(platform: Platform, workspace: string): void {
    const clightRoot = getClightRoot();
    const templateRoot = path.join(clightRoot, "templates", "app", platform);
    assertDirectory(templateRoot, `Clight app template was not found: ${templateRoot}`);

    const clightDir = toCmakePath(path.relative(workspace, clightRoot) || "Clight");
    const values: Record<string, string> = {
        PROJECT_NAME: sanitizeProjectName(path.basename(workspace)),
        CLIGHT_DIR: clightDir,
    };

    copyTemplateTree(templateRoot, workspace, values);
}

function copyTemplateTree(sourceRoot: string, destinationRoot: string, values: Record<string, string>): void {
    for (const entry of fs.readdirSync(sourceRoot, { withFileTypes: true })) {
        const sourcePath = path.join(sourceRoot, entry.name);
        const destinationPath = path.join(destinationRoot, entry.name);

        if (entry.isDirectory()) {
            copyTemplateTree(sourcePath, destinationPath, values);
            continue;
        }

        if (!entry.isFile()) {
            continue;
        }

        const content = renderTemplate(fs.readFileSync(sourcePath, { encoding: "utf8" }), values);
        writeFileIfMissing(destinationPath, content);
    }
}

function renderTemplate(content: string, values: Record<string, string>): string {
    let rendered = content;
    for (const [key, value] of Object.entries(values)) {
        rendered = rendered.replaceAll(`{{${key}}}`, value);
    }
    return rendered;
}

function sanitizeProjectName(value: string): string {
    const sanitized = value.replace(/[^A-Za-z0-9_]/g, "_");
    if (sanitized.length === 0) {
        return "clight_app";
    }
    return /^[A-Za-z_]/.test(sanitized) ? sanitized : `clight_${sanitized}`;
}

function toCmakePath(value: string): string {
    return value.replaceAll("\\", "/");
}

function writeFileIfMissing(filePath: string, content: string): void {
    if (fs.existsSync(filePath)) {
        return;
    }
    fs.mkdirSync(path.dirname(filePath), { recursive: true });
    fs.writeFileSync(filePath, content, { encoding: "utf8" });
}
