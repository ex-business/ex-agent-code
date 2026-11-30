# 后台宿主与桌面数据目录分离；仅管理本次部署记录的进程身份，不按进程名批量结束。
HOST_RUNNER = r'''
import json,os,pathlib,subprocess,sys,time
root=pathlib.Path(sys.argv[1]);program=sys.argv[2];key=sys.argv[3]
def save(v):
 name=root/('state-'+str(os.getpid())+'.json')
 with name.open('w') as f:json.dump(v,f);f.flush();os.fsync(f.fileno())
 os.replace(name,root/'host.json')
try:
 child=subprocess.Popen([program,'--remote-host',key],stdin=subprocess.DEVNULL,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,close_fds=True)
 identity=subprocess.run(['ps','-p',str(child.pid),'-o','lstart='],capture_output=True,text=True,env=dict(os.environ,LC_ALL='C'),timeout=5).stdout.strip()
 if not identity:raise RuntimeError('无法确认新宿主进程身份，已终止启动。')
 save({'state':1,'pid':child.pid,'processStart':identity,'supervisor':os.getpid()})
 total=0
 with (root/('host-'+str(os.getpid())+'.log')).open('xb') as log:
  os.chmod(log.name,0o600)
  while True:
   data=child.stdout.read(65536)
   if not data:break
   if total<16777216:log.write(data[:16777216-total])
   total+=len(data)
 code=child.wait()
 requested=json.loads((root/'host.json').read_text()).get('stopRequested')==1
 stopped=1 if requested and code==-15 else 0
 save({'state':2 if code==0 or stopped else 3,'pid':child.pid,'exitCode':code,'processStart':identity,'stopped':stopped})
except Exception as e:
 if 'child' in globals() and child.poll() is None:
  child.terminate()
  try:child.wait(timeout=5)
  except subprocess.TimeoutExpired:child.kill();child.wait()
 save({'state':4,'detail':str(e)[:2048]})
'''


def remote_host(p):
    import re
    root = path(p['path'])
    key = p.get('deployment', '')
    if not isinstance(key,str) or not re.fullmatch(r'[0-9a-f-]{36}',key):
        raise ValueError('部署标识无效。')
    parent = root/'.ex-agent-hosts'
    directory = parent/key
    if parent.is_symlink() or directory.is_symlink() or not directory.is_dir():
        raise ValueError('部署目录无效。')
    manifest_path=directory/'manifest.json'
    if manifest_path.is_symlink() or manifest_path.stat().st_size>16384:
        raise ValueError('部署清单无效。')
    manifest=json.loads(manifest_path.read_text())
    program=directory/'program'
    if manifest.get('id')!=key or manifest.get('program')!=str(program) or program.is_symlink():
        raise ValueError('部署程序身份不匹配。')
    if p['action']=='deploy.start':
        h=hashlib.sha256();count=0
        with program.open('rb') as stream:
            if not stat.S_ISREG(os.fstat(stream.fileno()).st_mode):raise ValueError('部署程序不是普通文件。')
            while True:
                data=stream.read(262144)
                if not data:break
                count+=len(data)
                if count>1073741824:raise ValueError('部署程序超过1GiB。')
                h.update(data)
        if h.hexdigest()!=manifest.get('sha256'):raise ValueError('部署程序已变化，拒绝启动。')
    status_path=directory/'host.json'
    status={'state':0}
    if status_path.exists():
        if status_path.is_symlink() or status_path.stat().st_size>16384:raise ValueError('宿主状态记录无效。')
        status=json.loads(status_path.read_text())
    alive=False
    if status.get('state')==1:
        identity=subprocess.run(['ps','-p',str(status['pid']),'-o','lstart='],capture_output=True,text=True,env=dict(os.environ,LC_ALL='C'),timeout=5)
        alive=bool(status.get('processStart')) and identity.stdout.strip()==status['processStart']
        if not alive:status={'state':4,'detail':'宿主进程身份不可确认，未操作其他进程。'}
    if p['action']=='deploy.start':
        # 文件锁串行启动，已有运行/待核对状态时不创建第二个宿主。
        lock=os.open(str(directory/'host.lock'),os.O_WRONLY|os.O_CREAT|os.O_NOFOLLOW,0o600)
        try:
            fcntl.flock(lock,fcntl.LOCK_EX|fcntl.LOCK_NB)
            latest=json.loads(status_path.read_text()) if status_path.exists() else {'state':0}
            if latest.get('state') not in (0,2,3) or latest.get('pending'):
                raise ValueError('宿主已运行或状态待核对，未重复启动。')
            runner=directory/'host-runner.py'
            if runner.is_symlink():raise ValueError('宿主启动脚本无效。')
            if runner.exists():
                if runner.stat().st_size>16384 or runner.read_text()!=HOST_RUNNER:raise ValueError('宿主启动脚本已变化。')
            else:
                with runner.open('x') as out:out.write(HOST_RUNNER)
                os.chmod(runner,0o600)
            atomic(status_path,{'state':0,'pending':1})
            subprocess.Popen([sys.executable,str(runner),str(directory),str(program),key],stdin=subprocess.DEVNULL,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL,close_fds=True,start_new_session=True)
            return {'state':0,'detail':'已请求启动，请查询宿主状态。','endpoint':manifest['info'].get('endpoint','')}
        finally:os.close(lock)
    if p['action']=='deploy.stop':
        if not alive:raise ValueError('宿主进程身份不可确认，未发送停止信号。')
        import signal
        status['stopRequested']=1;atomic(status_path,status)
        os.kill(status['pid'],signal.SIGTERM)
        return {'state':0,'detail':'已请求停止，请查询宿主状态。'}
    status['endpoint']=manifest['info'].get('endpoint','')
    if alive:
        try:
            value=remote_peer({'program':str(program),'endpoint':status['endpoint'],'params':{'action':'probe'}})
            status['ready']=1;status['server']=value
        except Exception as error:
            status['ready']=0;status['detail']=str(error)[:2048]
    return status
