"""Notebook 内核桥：stdio 仅传结构化事件，Jupyter sockets 留在独立进程。"""
import argparse
import atexit
import json
import os
import queue
import signal
import sys
import threading
import tempfile
import time

parser = argparse.ArgumentParser()
parser.add_argument('--cwd', required=True)
parser.add_argument('--kernel', default='python3')
args = parser.parse_args()
write_lock = threading.Lock()
commands = queue.Queue(maxsize=8)
manager = None
client = None
runtime = None
stopping = threading.Event()
cleanup_lock = threading.Lock()


def emit(kind, **values):
    with write_lock:
        sys.stdout.write(json.dumps({'type': kind, **values}, ensure_ascii=True) + '\n')
        sys.stdout.flush()


def cleanup():
    global manager, client, runtime
    with cleanup_lock:
        if client is not None:
            try:
                client.stop_channels()
            except Exception:
                pass
        if manager is not None:
            try:
                manager.shutdown_kernel(now=True)
            except Exception:
                pass
        if runtime is not None:
            runtime.cleanup()


def limited_output(content, output_type):
    # 活动富媒体原数据可保留，宿主展示仍由静态 Notebook 查看器的白名单处理。
    if output_type == 'stream':
        return {'output_type': 'stream', 'name': content.get('name', 'stdout'),
                'text': str(content.get('text', ''))[:262144]}
    if output_type == 'error':
        return {'output_type': 'error', 'ename': str(content.get('ename', 'Error'))[:256],
                'evalue': str(content.get('evalue', ''))[:4096],
                'traceback': [str(x)[:16384] for x in content.get('traceback', [])[:32]]}
    if output_type in ('display_data', 'execute_result'):
        data = {}
        for key in ('text/plain', 'image/png', 'image/jpeg'):
            value = content.get('data', {}).get(key)
            if isinstance(value, (str, list)):
                value = ''.join(value) if isinstance(value, list) else value
                if len(value) <= (4194304 if key.startswith('image/') else 262144):
                    data[key] = value
        result = {'output_type': output_type, 'data': data, 'metadata': {}}
        if output_type == 'execute_result':
            result['execution_count'] = content.get('execution_count')
        return result
    return None


def run():
    global manager, client, runtime
    try:
        from jupyter_client import KernelManager
        # 本机POSIX内核使用私有IPC目录，不向网络发布Jupyter通道。
        if os.name == 'posix':
            runtime = tempfile.TemporaryDirectory(prefix='ex-k-', dir='/tmp')
            manager = KernelManager(kernel_name=args.kernel, transport='ipc',
                                    ip=runtime.name + '/k',
                                    connection_file=runtime.name + '/connection.json')
        else:
            manager = KernelManager(kernel_name=args.kernel, ip='127.0.0.1')
        manager.start_kernel(cwd=args.cwd)
        if stopping.is_set():
            return
        client = manager.blocking_client()
        client.start_channels()
        client.wait_for_ready(timeout=25)
        emit(1, state=2, pid=getattr(manager.provisioner, 'pid', 0))
        while not stopping.is_set():
            try:
                command = commands.get(timeout=.2)
            except queue.Empty:
                if not manager.is_alive():
                    raise RuntimeError('内核进程已退出')
                continue
            if command['op'] == 'restart':
                emit(1, state=1)
                manager.restart_kernel(now=True)
                client.wait_for_ready(timeout=25)
                emit(1, state=2, pid=getattr(manager.provisioner, 'pid', 0))
                continue
            run_id = command['id']
            msg_id = client.execute(command['code'], store_history=True, allow_stdin=False,
                                    stop_on_error=True)
            count = None
            total = 0
            outputs = 0
            text_total = 0
            clipped = False
            clear_pending = False
            while not stopping.is_set():
                try:
                    message = client.get_iopub_msg(timeout=.3)
                except queue.Empty:
                    if not manager.is_alive():
                        raise RuntimeError('执行期间内核已退出')
                    continue
                if message.get('parent_header', {}).get('msg_id') != msg_id:
                    continue
                kind = message.get('msg_type') or message.get('header', {}).get('msg_type')
                content = message.get('content', {})
                if kind == 'execute_input':
                    count = content.get('execution_count')
                if kind == 'clear_output':
                    if content.get('wait', False):
                        clear_pending = True
                    else:
                        emit(2, id=run_id, clear=True)
                    continue
                out = limited_output(content, kind)
                if out is not None:
                    if clear_pending:
                        emit(2, id=run_id, clear=True)
                        clear_pending = False
                    size = len(json.dumps(out, ensure_ascii=True))
                    chars = len(str(out.get('text', ''))) + sum(len(x) for x in out.get('traceback', [])) + len(str(out.get('data', {}).get('text/plain', '')))
                    if outputs < 99 and total + size <= 4000000 and text_total + chars <= 511000:
                        text_total += chars
                        outputs += 1
                        total += size
                        emit(2, id=run_id, output=out)
                    elif not clipped:
                        clipped = True
                        emit(2, id=run_id, output={'output_type': 'stream', 'name': 'stderr',
                             'text': '\n输出超过宿主预算，后续显示已截断。\n'})
                if kind == 'status' and content.get('execution_state') == 'idle':
                    break
            emit(3, id=run_id, execution_count=count)
            emit(1, state=2)
    except Exception as error:
        # 主线程主动关闭通道时，工作线程可能正等待消息；这不是执行故障。
        if not stopping.is_set():
            emit(4, message='内核连接或执行失败：' + str(error)[:1000])
        stopping.set()
    finally:
        cleanup()
        emit(1, state=0)
        # 主线程可能正等待 stdin；退出码必须反映独立服务已经结束。
        os._exit(0)


def stop(_signum=None, _frame=None):
    stopping.set()
    cleanup()
    raise SystemExit(0)


signal.signal(signal.SIGTERM, stop)
signal.signal(signal.SIGINT, stop)
atexit.register(cleanup)
threading.Thread(target=run, daemon=False).start()
try:
    for line in sys.stdin:
        if len(line) > 2097152:
            emit(4, message='内核请求超过容量限制')
            continue
        command = json.loads(line)
        op = command.get('op')
        if op == 'shutdown':
            break
        if op == 'interrupt':
            if manager is not None:
                manager.interrupt_kernel()
        elif op in ('execute', 'restart'):
            commands.put_nowait(command)
except Exception as error:
    emit(4, message='内核控制请求失败：' + str(error)[:1000])
finally:
    stopping.set()
    cleanup()
