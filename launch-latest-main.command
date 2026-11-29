#!/bin/bash
set -euo pipefail
# Finder 启动不继承交互式 Shell 配置，显式提供构建工具路径。
export PATH="/opt/homebrew/bin:/usr/bin:/bin:/usr/sbin:/sbin:${PATH:-}"
launcher_root="$(cd -- "$(dirname -- "$0")" && pwd)"
swift_cache="${HOME}/Library/Caches/EXAgentCode/SwiftModules"
mkdir -p "$swift_cache"
exec /usr/bin/swift -module-cache-path "$swift_cache" "$launcher_root/tools/launch-main.swift" --repository "$launcher_root" "$@"
