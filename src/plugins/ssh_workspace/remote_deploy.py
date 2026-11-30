# 安装目录按部署ID隔离；不覆盖现有版本，不停止任何已有远程进程。
def remote_deploy(p):
    import platform
    import re
    machine={'aarch64':'arm64','AMD64':'x86_64'}.get(platform.machine(),platform.machine())
    root = path(p['path'])
    key = p.get('deployment', '')
    if not isinstance(key, str) or not re.fullmatch(r'[0-9a-f-]{36}', key):
        raise ValueError('部署标识无效。')
    directory = root / '.ex-agent-hosts'
    if directory.is_symlink():
        raise ValueError('部署目录不允许符号链接。')
    directory.mkdir(mode=0o700, exist_ok=True)
    target = directory / key
    if p['action'] == 'deploy.prepare':
        if p.get('system') != platform.system() or p.get('machine') != machine:
            raise ValueError('本地产物与远程操作系统/架构不匹配。')
        target.mkdir(mode=0o700)
        return {'file': '.ex-agent-hosts/' + key + '/program', 'system': platform.system(), 'machine': machine}
    if target.is_symlink() or not target.is_dir():
        raise ValueError('部署版本目录无效。')
    program = target / 'program'
    fd = os.open(str(program), os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK)
    try:
        before = os.fstat(fd)
        if not stat.S_ISREG(before.st_mode) or before.st_size > 1073741824:
            raise ValueError('部署文件无效。')
        h = hashlib.sha256()
        count = 0
        while True:
            data = os.read(fd, 262144)
            if not data: break
            count += len(data)
            if count > 1073741824: raise ValueError('部署文件超过1GiB。')
            h.update(data)
        after = os.fstat(fd)
        if (before.st_size,before.st_mtime_ns,before.st_ctime_ns)!=(after.st_size,after.st_mtime_ns,after.st_ctime_ns) or h.hexdigest() != p.get('sha256'):
            raise ValueError('部署校验不一致。')
        # 仅安装本次上传且校验通过的版本；保留旧版本和活动端点，不自动切换。
        os.fchmod(fd, 0o700)
        if (program.stat().st_dev,program.stat().st_ino)!=(before.st_dev,before.st_ino):
            raise ValueError('部署文件身份变化，未验证。')
        import resource
        def limits(): resource.setrlimit(resource.RLIMIT_FSIZE, (16384,16384))
        with (target/'probe.stdout').open('xb') as out, (target/'probe.stderr').open('xb') as err:
            info = subprocess.run([str(program), '--remote-host-info', key], stdout=out, stderr=err, timeout=15, preexec_fn=limits)
        info.stdout=(target/'probe.stdout').read_bytes()
        info.stderr=(target/'probe.stderr').read_bytes()
        if info.returncode or len(info.stdout)>4096 or len(info.stderr)>16384:
            raise ValueError('远程EX运行依赖或协议检查失败，版本目录保留。')
        value = json.loads(info.stdout)
        if value.get('protocol') != 1 or value.get('system') != platform.system() or value.get('machine') != machine:
            raise ValueError('远程EX协议或架构检查不匹配。')
        atomic(target / 'manifest.json', {'id':key,'sha256':h.hexdigest(),'program':str(program),'info':value,'state':2})
        return {'id':key,'sha256':h.hexdigest(),'program':str(program),'info':value,'state':2}
    finally:
        os.close(fd)
