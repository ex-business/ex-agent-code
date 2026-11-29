#!/usr/bin/env swift
import AppKit
import Foundation
import Darwin

// 独立检出和文件锁隔离启动流程；失败不退出现有程序，也不回退启动旧构建。
struct LaunchFailure: Error { let message: String }
func fail(_ message: String) throws -> Never { throw LaunchFailure(message: message) }
func run(_ program: String, _ arguments: [String], at directory: URL? = nil) throws -> String {
    let process = Process(); process.executableURL = URL(fileURLWithPath: program)
    process.arguments = arguments; process.currentDirectoryURL = directory
    let output = Pipe(); process.standardOutput = output; process.standardError = FileHandle.standardError
    try process.run()
    let bytes = output.fileHandleForReading.readDataToEndOfFile(); process.waitUntilExit()
    guard process.terminationStatus == 0 else { try fail("执行失败：\(program) \(arguments.first ?? "")，退出码 \(process.terminationStatus)") }
    return String(decoding: bytes, as: UTF8.self).trimmingCharacters(in: .whitespacesAndNewlines)
}
func wait(until condition: () -> Bool, seconds: TimeInterval) -> Bool {
    let deadline = Date().addingTimeInterval(seconds)
    while !condition() && Date() < deadline { RunLoop.current.run(until: Date().addingTimeInterval(0.1)) }
    return condition()
}
func main() throws {
    let fm = FileManager.default
    let args = CommandLine.arguments
    let script = URL(fileURLWithPath: args[0]).standardizedFileURL
    let repository: URL
    if let i = args.firstIndex(of: "--repository"), args.indices.contains(i + 1) { repository = URL(fileURLWithPath: args[i + 1]) }
    else { repository = script.deletingLastPathComponent().deletingLastPathComponent() }
    let remote = try run("/usr/bin/git", ["remote", "get-url", "origin"], at: repository)
    guard !remote.isEmpty else { try fail("仓库没有 origin 地址。") }
    let cache = fm.homeDirectoryForCurrentUser.appendingPathComponent("Library/Caches/EXAgentCode/LatestMain")
    try fm.createDirectory(at: cache, withIntermediateDirectories: true)
    let lock = Darwin.open(cache.appendingPathComponent("launch.lock").path, O_CREAT | O_RDWR, S_IRUSR | S_IWUSR)
    guard lock >= 0 else { try fail("无法创建启动锁。") }
    defer { flock(lock, LOCK_UN); Darwin.close(lock) }
    guard flock(lock, LOCK_EX | LOCK_NB) == 0 else { try fail("另一个最新 main 启动流程正在运行。") }
    let checkout = cache.appendingPathComponent("source")
    print("检查远端最新 main")
    if !fm.fileExists(atPath: checkout.path) { _ = try run("/usr/bin/git", ["clone", "--branch", "main", "--single-branch", remote, checkout.path]) }
    guard try run("/usr/bin/git", ["remote", "get-url", "origin"], at: checkout) == remote else { try fail("启动缓存的仓库来源不一致。") }
    guard try run("/usr/bin/git", ["status", "--porcelain"], at: checkout).isEmpty else { try fail("启动缓存含未提交修改，请先人工检查；不会覆盖。") }
    guard try run("/usr/bin/git", ["branch", "--show-current"], at: checkout) == "main" else { try fail("启动缓存不在 main 分支。") }
    _ = try run("/usr/bin/git", ["fetch", "origin", "main"], at: checkout)
    _ = try run("/usr/bin/git", ["merge", "--ff-only", "origin/main"], at: checkout)
    let commit = try run("/usr/bin/git", ["rev-parse", "HEAD"], at: checkout)
    guard commit == (try run("/usr/bin/git", ["rev-parse", "origin/main"], at: checkout)) else { try fail("本地与远端 main 不一致。") }
    let cmake = "/opt/homebrew/bin/cmake"
    guard fm.isExecutableFile(atPath: cmake) else { try fail("未找到 Homebrew CMake。") }
    print("构建最新 main：\(commit)")
    _ = try run(cmake, ["--preset", "macos-debug"], at: checkout)
    _ = try run(cmake, ["--build", "build/debug", "--target", "ex-agent-code", "-j", "4"], at: checkout)
    let built = checkout.appendingPathComponent("build/debug/src/ex-agent-code.app")
    guard fm.isExecutableFile(atPath: built.appendingPathComponent("Contents/MacOS/ex-agent-code").path) else { try fail("构建没有生成可执行应用。") }
    if args.contains("--build-only") { print("构建完成，未退出或启动应用：\(commit)"); return }
    let applications = fm.homeDirectoryForCurrentUser.appendingPathComponent("Applications")
    try fm.createDirectory(at: applications, withIntermediateDirectories: true)
    // 每个提交使用独立安装目录，避免覆盖运行中的二进制以及同名旧 Bundle ID。
    let installed = applications.appendingPathComponent("EX Agent Code Main-\(commit.prefix(12)).app")
    if !fm.fileExists(atPath: installed.path) {
        let staged = applications.appendingPathComponent(".EX-Main-\(UUID().uuidString).app")
        try fm.copyItem(at: built, to: staged)
        let info = staged.appendingPathComponent("Contents/Info.plist")
        guard var values = try PropertyListSerialization.propertyList(from: Data(contentsOf: info), format: nil) as? [String: Any] else { try fail("构建产物的 Info.plist 无效。") }
        values["CFBundleIdentifier"] = "com.exbusiness.agentcode.main"
        values["EXMainCommit"] = commit
        let data = try PropertyListSerialization.data(fromPropertyList: values, format: .xml, options: 0)
        try fm.removeItem(at: info); try data.write(to: info)
        try fm.moveItem(at: staged, to: installed)
    }
    // 缓存产物也必须完整且与本次构建一致，校验失败时保留现有运行实例。
    guard let installedInfo = try PropertyListSerialization.propertyList(from: Data(contentsOf: installed.appendingPathComponent("Contents/Info.plist")), format: nil) as? [String: Any],
          installedInfo["EXMainCommit"] as? String == commit,
          installedInfo["CFBundleIdentifier"] as? String == "com.exbusiness.agentcode.main",
          fm.isExecutableFile(atPath: installed.appendingPathComponent("Contents/MacOS/ex-agent-code").path),
          fm.contentsEqual(atPath: built.appendingPathComponent("Contents/MacOS/ex-agent-code").path, andPath: installed.appendingPathComponent("Contents/MacOS/ex-agent-code").path)
    else { try fail("已安装产物与最新构建不一致，请人工检查安装目录；现有实例保持运行。") }
    func instances() -> [NSRunningApplication] {
        NSWorkspace.shared.runningApplications.filter { app in
            let id = app.bundleIdentifier ?? ""
            return (id.hasPrefix("com.exbusiness.agentcode") && id != "com.exbusiness.agentcode.launcher") || (id.hasPrefix("dev.ex.") && (app.localizedName ?? "").hasPrefix("EX "))
        }
    }
    let previous = instances()
    for app in previous { _ = app.terminate() }
    guard wait(until: { previous.allSatisfy { $0.isTerminated } }, seconds: 30) else { try fail("旧实例未退出，可能等待未保存文件确认。请处理后再次启动；不会强制结束或打开第二个实例。") }
    guard instances().isEmpty else { try fail("检测到其他 EX 实例刚被启动，请关闭后重试。") }
    let configuration = NSWorkspace.OpenConfiguration(); configuration.createsNewApplicationInstance = false
    var finished = false; var launchError: Error?; var launched: NSRunningApplication?
    NSWorkspace.shared.openApplication(at: installed, configuration: configuration) { app, error in launched = app; launchError = error; finished = true }
    guard wait(until: { finished }, seconds: 30), launchError == nil, let app = launched else { try fail("启动失败：\(launchError?.localizedDescription ?? "超时")") }
    guard wait(until: { !app.isTerminated && instances().count == 1 }, seconds: 10), app.bundleURL?.standardizedFileURL == installed.standardizedFileURL else { try fail("启动后实例数量或执行目录不符合预期。") }
    print("已启动唯一最新 main：\(commit)，PID \(app.processIdentifier)，路径 \(installed.path)")
}
do { try main() } catch let error as LaunchFailure { fputs("启动失败：\(error.message)\n", stderr); exit(1) } catch { fputs("启动失败：\(error.localizedDescription)\n", stderr); exit(1) }
