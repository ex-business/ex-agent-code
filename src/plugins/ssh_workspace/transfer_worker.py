# 文件传输在独立进程完成；SFTP只写独立暂存区，最终发布不得覆盖已有文件。
import hashlib
import json
import os
import pathlib
import re
import selectors
import time
import stat
import subprocess
import sys
import uuid

LIMIT = 1024 * 1024 * 1024
REMOTE = r'''
import hashlib,json,os,pathlib,stat,sys,uuid
p=json.load(sys.stdin)
root=pathlib.Path(p['root']).resolve(strict=True)
parts=p['file'].split('/')
if not root.is_dir() or any(v in ('','.','..') for v in parts):raise ValueError('远程相对路径无效。')
fd=os.open(str(root),os.O_RDONLY|os.O_DIRECTORY|os.O_NOFOLLOW)
try:
 for part in parts[:-1]:
  child=os.open(part,os.O_RDONLY|os.O_DIRECTORY|os.O_NOFOLLOW,dir_fd=fd);os.close(fd);fd=child
 name=parts[-1]
 stage=root/('.ex-transfer-'+p['id'])
 if p['action']=='prepare':
  stage.mkdir(mode=0o700)
  if p['direction']==1:
   try:os.stat(name,dir_fd=fd,follow_symlinks=False)
   except FileNotFoundError:pass
   else:raise ValueError('远端目标已存在，未覆盖。')
   result={'stage':str(stage/'payload')}
  else:
   source=os.open(name,os.O_RDONLY|os.O_NOFOLLOW|os.O_NONBLOCK,dir_fd=fd)
   try:
    before=os.fstat(source)
    if not stat.S_ISREG(before.st_mode) or before.st_size>1073741824:raise ValueError('远端文件不是1GiB以内的普通文件。')
    h=hashlib.sha256();count=0
    with open(stage/'payload','xb') as out:
     os.chmod(stage/'payload',0o600)
     while True:
      chunk=os.read(source,262144)
      if not chunk:break
      count+=len(chunk)
      if count>1073741824:raise ValueError('远端文件超过1GiB。')
      h.update(chunk);out.write(chunk)
     out.flush();os.fsync(out.fileno())
    after=os.fstat(source)
    if (before.st_size,before.st_mtime_ns,before.st_ctime_ns)!=(after.st_size,after.st_mtime_ns,after.st_ctime_ns):raise ValueError('创建快照时源文件变化，未开始下载。')
    result={'stage':str(stage/'payload'),'sha256':h.hexdigest(),'size':count}
   finally:os.close(source)
 else:
  # 不跟随暂存目录/文件的符号链接；发布使用link的排他语义，竞争时不覆盖目标。
  sf=os.open(str(stage),os.O_RDONLY|os.O_DIRECTORY|os.O_NOFOLLOW)
  try:
   src=os.open('payload',os.O_RDONLY|os.O_NOFOLLOW|os.O_NONBLOCK,dir_fd=sf)
   try:
    info=os.fstat(src)
    if not stat.S_ISREG(info.st_mode) or info.st_nlink!=1 or info.st_size>1073741824:raise ValueError('远端暂存文件无效。')
    h=hashlib.sha256()
    count=0
    while True:
     data=os.read(src,262144)
     if not data:break
     count+=len(data)
     if count>1073741824:raise ValueError('暂存文件超过1GiB。')
     h.update(data)
    if h.hexdigest()!=p['sha256'] or info.st_size!=p['size']:raise ValueError('上传校验不一致，未发布。')
    current=os.stat('payload',dir_fd=sf,follow_symlinks=False)
    if (current.st_ino,current.st_dev,current.st_size,current.st_mtime_ns)!=(info.st_ino,info.st_dev,info.st_size,info.st_mtime_ns):raise ValueError('暂存文件变化，未发布。')
    os.chmod('payload',0o600,dir_fd=sf,follow_symlinks=False)
    os.link('payload',name,src_dir_fd=sf,dst_dir_fd=fd,follow_symlinks=False);os.fsync(fd)
    result={'sha256':h.hexdigest(),'size':info.st_size,'file':p['file'],'state':2}
   finally:os.close(src)
  finally:os.close(sf)
 print(json.dumps(result))
finally:os.close(fd)
'''


def quote(value):
    # SFTP批处理的双引号语法与shell不同；通配符必须转义，拒绝换行注入。
    if any(ord(c) < 32 for c in value):
        raise ValueError('路径含控制字符。')
    return '"' + ''.join('\\'+c if c in '\\"*?[]' else c for c in value) + '"'


def bounded(command, data, timeout):
    # 同时消费两个管道，限制累计输出，防止恶意远端日志拖垮worker。
    process = subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    selector = selectors.DefaultSelector()
    selector.register(process.stdout, selectors.EVENT_READ, 0)
    selector.register(process.stderr, selectors.EVENT_READ, 1)
    os.set_blocking(process.stdin.fileno(), False)
    selector.register(process.stdin, selectors.EVENT_WRITE, 2)
    sent = 0
    output = [bytearray(), bytearray()]
    deadline = time.monotonic() + timeout
    try:
        while selector.get_map():
            if time.monotonic() > deadline: raise ValueError('传输子进程超时，发布状态待核对。')
            for key, _ in selector.select(.2):
                if key.data == 2:
                    if sent < len(data): sent += os.write(process.stdin.fileno(), data[sent:sent+4096])
                    if sent == len(data): selector.unregister(process.stdin); process.stdin.close()
                    continue
                chunk = os.read(key.fileobj.fileno(), 4096)
                if not chunk:
                    selector.unregister(key.fileobj); continue
                output[key.data].extend(chunk)
                if len(output[key.data]) > 16384: raise ValueError('传输子进程输出超过16KiB，发布状态待核对。')
        return process.wait(timeout=max(1,deadline-time.monotonic())), bytes(output[0]), bytes(output[1])
    finally:
        selector.close()
        if process.poll() is None: process.kill()
        process.wait()


def run():
    p = json.load(sys.stdin)
    if p['direction'] not in (1, 2) or not re.fullmatch(r'[A-Za-z0-9][A-Za-z0-9_.-]{0,127}', p['alias']):
        raise ValueError('传输方向或SSH别名无效。')
    remote = p['file']
    if not isinstance(remote, str) or len(remote) > 4096 or any(v in ('', '.', '..') for v in remote.split('/')):
        raise ValueError('请使用仓库内相对路径。')
    local = pathlib.Path(p['local'])
    if not local.is_absolute() or len(str(local)) > 4096:
        raise ValueError('本地文件必须为绝对路径。')
    for value in (remote, str(local), p['root']):
        quote(value)
    options = ['-oBatchMode=yes', '-oStrictHostKeyChecking=yes', '-oForwardAgent=no',
               '-oClearAllForwardings=yes', '-oControlMaster=no', '-oControlPath=none',
               '-oConnectTimeout=10', '-oServerAliveInterval=10', '-oServerAliveCountMax=2']
    if p.get('config'):
        options += ['-F', p['config']]
    def rpc(value):
        code, output, errors = bounded(['ssh'] + options + [p['alias'], "python3 -c '" + REMOTE.replace("'", "'\\''") + "'"], json.dumps(value).encode(), 180)
        if code:
            raise ValueError('远端文件准备或发布失败，资料保留：'+errors.decode('utf-8','replace')[-2000:])
        return json.loads(output)
    cache = pathlib.Path(p['cache'])
    cache.mkdir(mode=0o700, parents=True, exist_ok=False)
    payload = cache / 'payload'
    value = dict(root=p['root'], file=remote, id=p['id'], direction=p['direction'], action='prepare')
    size = 0
    digest = hashlib.sha256()
    if p['direction'] == 1:
        # 固定源快照，防止传输期间用户编辑造成两端内容不一致。
        fd = os.open(str(local), os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK)
        try:
            before = os.fstat(fd)
            if not stat.S_ISREG(before.st_mode) or before.st_size > LIMIT:
                raise ValueError('上传仅支持1GiB以内普通文件。')
            with payload.open('xb') as out:
                os.chmod(payload, 0o600)
                while True:
                    chunk = os.read(fd, 262144)
                    if not chunk: break
                    size += len(chunk)
                    if size > LIMIT: raise ValueError('源文件超过1GiB。')
                    digest.update(chunk); out.write(chunk)
                out.flush(); os.fsync(out.fileno())
            after = os.fstat(fd)
            if (before.st_size,before.st_mtime_ns,before.st_ctime_ns)!=(after.st_size,after.st_mtime_ns,after.st_ctime_ns):
                raise ValueError('创建快照时源文件变化，未上传。')
        finally: os.close(fd)
    elif local.exists() or local.is_symlink():
        raise ValueError('本地目标已存在，未覆盖。')
    prepared = rpc(value)
    stage = prepared['stage']
    command = ('put ' + quote(str(payload)) + ' ' + quote(stage) if p['direction']==1
               else 'get ' + quote(stage) + ' ' + quote(str(payload)))
    code, output, errors = bounded(['sftp'] + options + ['-b', '-', p['alias']], (command+'\n').encode(), 600)
    if code:
        raise ValueError('SFTP传输失败，暂存文件保留：'+errors.decode('utf-8','replace')[-2000:])
    if p['direction']==1:
        value.update(action='publish',sha256=digest.hexdigest(),size=size)
        result=rpc(value)
    else:
        with payload.open('rb') as stream:
            before=os.fstat(stream.fileno())
            while True:
                chunk=stream.read(262144)
                if not chunk:break
                size+=len(chunk)
                if size>LIMIT:raise ValueError('下载文件超过1GiB。')
                digest.update(chunk)
            after=os.fstat(stream.fileno())
        if (before.st_ino,before.st_dev,before.st_size,before.st_mtime_ns,before.st_ctime_ns)!=(after.st_ino,after.st_dev,after.st_size,after.st_mtime_ns,after.st_ctime_ns):
            raise ValueError('下载暂存文件变化，未发布。')
        if size!=prepared['size'] or digest.hexdigest()!=prepared['sha256']:
            raise ValueError('下载校验失败，暂存文件保留。')
        current=payload.lstat()
        if (current.st_ino,current.st_dev,current.st_size,current.st_mtime_ns,current.st_ctime_ns)!=(after.st_ino,after.st_dev,after.st_size,after.st_mtime_ns,after.st_ctime_ns):
            raise ValueError('下载发布前暂存文件变化，未发布。')
        os.chmod(payload,0o600)
        # 同一文件系统以硬链接排他发布，不覆盖后来创建的本地文件。
        os.link(payload,local,follow_symlinks=False)
        result=dict(state=2,size=size,sha256=digest.hexdigest(),file=remote)
    result.update(local=str(local),cache=str(cache),remoteStage=stage)
    return result

try:
    print(json.dumps(dict(ok=True,result=run()),ensure_ascii=False))
except Exception as error:
    print(json.dumps(dict(ok=False,error=str(error)[:4096]),ensure_ascii=False))
