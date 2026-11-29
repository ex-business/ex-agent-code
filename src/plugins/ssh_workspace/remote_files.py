# 远程文件只允许已绑定仓库内的普通UTF-8文件；目录fd逐级打开，拒绝符号链接逃逸。
import base64
import fcntl
import hashlib
import stat


def remote_file(p):
    root = path(p['path'])
    name = p.get('file', '')
    parts = name.split('/') if isinstance(name, str) else []
    if not parts or len(name) > 4096 or any(x in ('', '.', '..') or '\x00' in x for x in parts):
        raise ValueError('请输入仓库内相对文件路径。')
    parent = os.open(str(root), os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW)
    try:
        for part in parts[:-1]:
            child = os.open(part, os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW, dir_fd=parent)
            os.close(parent)
            parent = child
        fd = os.open(parts[-1], os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK, dir_fd=parent)
        try:
            fcntl.flock(fd, fcntl.LOCK_EX)
            before = os.fstat(fd)
            if not stat.S_ISREG(before.st_mode) or before.st_nlink != 1 or before.st_size > 131072:
                raise ValueError('首版远程编辑仅支持128KiB以内、无硬链接的普通文本文件。')
            raw = bytearray()
            while len(raw) <= 131072:
                chunk = os.read(fd, min(16384, 131073-len(raw)))
                if not chunk:
                    break
                raw.extend(chunk)
            raw = bytes(raw)
            after = os.fstat(fd)
            if (before.st_size, before.st_mtime_ns, before.st_ctime_ns) != (after.st_size, after.st_mtime_ns, after.st_ctime_ns):
                raise ValueError('读取时远端文件发生变化，请重试。')
            raw.decode('utf-8')
            if b'\x00' in raw or len(raw) > 131072:
                raise ValueError('远程文件不是支持的UTF-8文本。')
            version = hashlib.sha256(raw).hexdigest()
            if p['action'] == 'file.read':
                return {'file': name, 'version': version, 'content': base64.b64encode(raw).decode(), 'state': 0}
            content = base64.b64decode(p.get('content', ''), validate=True)
            content.decode('utf-8')
            if len(content) > 131072 or b'\x00' in content:
                raise ValueError('待同步文本超过128KiB或编码不受支持。')
            if p.get('version') != version:
                return {'state': 2, 'version': version, 'detail': '远端已变化，保留本地修改，请重新读取后合并。'}
            # 写临时文件后再次核对原文件身份/大小/mtime；失败保留临时资料，不强行覆盖。
            temporary = '.ex-edit-' + str(uuid.uuid4())
            out = os.open(temporary, os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW, 0o600, dir_fd=parent)
            try:
                with os.fdopen(out, 'wb') as stream:
                    stream.write(content)
                    stream.flush()
                    os.fchmod(stream.fileno(), stat.S_IMODE(before.st_mode))
                    os.fsync(stream.fileno())
                current = os.stat(parts[-1], dir_fd=parent, follow_symlinks=False)
                if (current.st_dev, current.st_ino, current.st_size, current.st_mtime_ns) != (before.st_dev, before.st_ino, before.st_size, before.st_mtime_ns):
                    return {'state': 2, 'detail': '保存时远端再次变化，未覆盖；临时文件保留。'}
                os.replace(temporary, parts[-1], src_dir_fd=parent, dst_dir_fd=parent)
                os.fsync(parent)
            except Exception:
                raise
            return {'state': 0, 'version': hashlib.sha256(content).hexdigest(), 'file': name}
        finally:
            os.close(fd)
    finally:
        os.close(parent)


def remote_peer(p):
    program, endpoint = p.get('program'), p.get('endpoint')
    if any(not isinstance(v, str) or not v.startswith('/') or len(v)>4096 or '\x00' in v for v in (program, endpoint)):
        raise ValueError('远程EX程序与控制端点必须为绝对路径。')
    # 不转发任意CLI命令；所有配对/聊天权限由远端独立插件再次验证。
    command = [program, 'control', '--endpoint', endpoint, 'ssh.peer', json.dumps(p.get('params', {}), ensure_ascii=False)]
    process = subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
    import selectors
    selector = selectors.DefaultSelector()
    selector.register(process.stdout, selectors.EVENT_READ)
    output = bytearray()
    deadline = time.monotonic() + 20
    try:
        while True:
            if time.monotonic() >= deadline:
                raise ValueError('远端接口超时，操作结果待核对。')
            if not selector.select(.1):
                continue
            data = os.read(process.stdout.fileno(), 65536)
            if not data:
                break
            output.extend(data)
            if len(output) > 262144:
                raise ValueError('远端响应超过容量。')
        value = json.loads(output)
        if not value.get('ok'):
            error = value.get('error', {})
            raise ValueError(error.get('message', '远端请求失败。') if isinstance(error, dict) else str(error))
        return value['result']
    finally:
        selector.close()
        if process.poll() is None:
            process.kill()
        process.wait()
