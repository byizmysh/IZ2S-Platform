"""Optional local test. Shares only a temporary read-only directory on loopback."""
import os,socket,tempfile,pathlib,subprocess,sys,time,signal
with tempfile.TemporaryDirectory() as d:
 base=pathlib.Path(d)
 home=base/'share'
 home.mkdir()
 (home/'test folder').mkdir()
 (home/'test folder'/'hello.txt').write_text('hello')
 with socket.socket() as sock:
  sock.bind(('127.0.0.1',0))
  port=sock.getsockname()[1]
 cfg=base/'sample.conf'
 cfg.write_text(f'''[global]
log level = 0
interfaces = 127.0.0.1
bind interfaces only = yes
smb ports = {port}
netbios name = IZTEST
log file = {base}/srv.log
lock directory = {base}
state directory = {base}
private dir = {base}
cache directory = {base}
pid directory = {base}
ncalrpc dir = {base}/rpc
map to guest = Bad User
guest account = {os.environ["USER"]}
server min protocol = SMB2
disable netbios = yes
load printers = no
printing = bsd
printcap name = /dev/null
[fixture]
guest only = yes
guest ok = yes
read only = yes
path = {home}
''')
 srv=subprocess.Popen(['smbd','--debug-stdout','-l',str(base),'-F','--no-process-group','-s',str(cfg)],start_new_session=True)
 try:
  time.sleep(.8)
  if srv.poll()!=None:
   print(srv.returncode)
   sys.exit(1)
  cmd=sys.argv[1:]
  subprocess.run(cmd,env=dict(os.environ,IZ_SMB=f'smb://127.0.0.1:{port}/fixture'),check=True,timeout=40)
 finally:
  if srv.poll()==None:os.killpg(srv.pid,signal.SIGTERM);srv.wait(timeout=5)
