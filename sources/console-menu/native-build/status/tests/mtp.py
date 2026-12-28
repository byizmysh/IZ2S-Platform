"""Exercise the production MTP responder with a packet-level host, no USB hardware."""
from pathlib import Path
from struct import pack, unpack, unpack_from
from tempfile import TemporaryDirectory
from subprocess import Popen, PIPE, run

test = Path(__file__).resolve().parent
native = test.parents[1] / 'native'
block = 256*1024
storage = 0x10001
root_id = 0xffffffff

def string(s):
    u = s.encode('utf-16le')
    return bytes([1+len(u)//2])+u+b'\0\0'

def info(name, size, folder=False, sid=storage):
    return pack('<IHHI40x',sid,0x3001 if folder else 0x3000,0,size)+string(name)+bytes(3)

def record(data):
    proc.stdin.write(pack('<I',len(data))+data)

def request(op,*args,payload=None,response=0x2001,split=False,disconnect=False):
    global tx
    tx += 1
    record(pack('<IHHI'+'I'*len(args),12+len(args)*4,1,op,tx,*args))
    if payload is not None:
        head=pack('<IHHI',12+len(payload),2,op,tx)
        if split:
            record(head)
        else:
            payload=head+payload
        if disconnect:
            record(payload[:block])
            proc.stdin.close()
            return
        for i in range(0,len(payload),block):
            record(payload[i:i+block])
        if not len(payload)%block:
            record(b'')
    proc.stdin.flush()
    out=bytearray()
    while True:
        n,=unpack('<I',proc.stdout.read(4))
        out.extend(proc.stdout.read(n&0x7fffffff))
        if not n>>31:
            continue
        size,kind,code,ident=unpack_from('<IHHI',out)
        assert ident==tx and size==len(out)
        if kind==2:
            assert code==op
            data=bytes(out[12:])
            out.clear()
        else:
            assert kind==3 and code==response,(hex(op),hex(code),hex(response))
            return locals().get('data',b''),unpack('<'+'I'*((size-12)//4),out[12:])

with TemporaryDirectory() as tmp:
    cwd=Path(tmp)
    sd=cwd/'sdmc:'
    sd.mkdir()
    run(['cc','-std=gnu11','-O1','-g','-Wall','-Wextra','-Werror','-no-pie',
         '-fsanitize=address,undefined','-fno-sanitize-recover=all','-I',native,
         test/'mtp-transport.c',native/'mtp-wire.c','-o',cwd/'mtp'],check=True)
    games, apps = storage + 1, storage + 2
    (sd/'Games').mkdir()
    (sd/'switch').mkdir()
    tx=0
    with Popen([cwd/'mtp'],cwd=cwd,stdin=PIPE,stdout=PIPE) as proc:
        assert string('IZ2S') in request(0x1001)[0]
        request(0x1004,response=0x2003)
        request(0x1002,1)
        assert request(0x1004)[0]==pack('<IIII',3,storage,games,apps)
        request(0x1005,apps+1,response=0x2008)
        request(0x1007,storage-1,0,root_id,response=0x2008)
        def handles(sid, parent=root_id):
            packet=request(0x1007,sid,0,parent)[0]
            n=unpack_from('<I',packet)[0]
            return unpack_from('<'+'I'*n,packet,4)
        folders=handles(storage)
        assert len(folders)==2
        for sid, label, folder in [(games,'Games','Games'),(apps,'Apps','switch')]:
            assert string(label) in request(0x1005,sid)[0]
            assert not handles(sid)
            parent=next(h for h in folders if string(folder) in request(0x1008,h)[0])
            assert not handles(storage,parent)
            request(0x1007,sid,0,parent,response=0x201a)
            request(0x100c,sid,parent,payload=info('bad',0,sid=sid),response=0x201a)
            request(0x100c,sid,root_id,payload=info('../bad',0,sid=sid),response=0x201d)
            result=request(0x100c,sid,root_id,payload=info('test.bin',3,sid=sid))[1]
            assert result[:2]==(sid,0)
            request(0x100d,payload=b'abc')
            assert (sd/folder/'test.bin').read_bytes()==b'abc' and not (sd/'test.bin').exists()
            h,=handles(sid)
            via_sd,=handles(storage,parent)
            assert h!=via_sd and h==result[2]
            for handle, expected in [(h,sid),(via_sd,storage)]:
                assert unpack_from('<I',request(0x1008,handle)[0])[0]==expected
                assert request(0x9803,handle,0xdc01)[0]==pack('<I',expected)
                assert request(0x1009,handle)[0]==b'abc'
            assert request(0x9803,h,0xdc41)!=request(0x9803,via_sd,0xdc41)
            request(0x100c,storage,parent,payload=info('test.bin',2),response=0x200e)
            sub=request(0x100c,storage,parent,payload=info('nested',0,True))[1][-1]
            assert not handles(storage,sub)
            shortcut=next(k for k in handles(sid) if k!=h)
            assert not handles(sid,shortcut)
            props=pack('<IIHH',1,0,0xdc07,0xffff)+string('small.bin')
            request(0x9808,sid,shortcut,0x3000,0,1,payload=props)
            request(0x100d,payload=b'x')
            assert request(0x1009,handles(storage,sub)[0])[0]==b'x'
            assert len(handles(sid,0))==3
        assert len(handles(root_id))==6 and len(handles(root_id,0))==14
        request(0x1003)
        for folder in ('Games','switch'):
            (sd/folder/'test.bin').unlink()
            (sd/folder/'nested'/'small.bin').unlink()
            (sd/folder/'nested').rmdir()
        request(0x1002,5)
        print('PASS MTP Games, Apps, SD Card: simultaneous storage, shared contents, distinct IDs, nested writes')

        assert string('SD Card') in request(0x1005,storage)[0]
        request(0x1007,storage,0,root_id)
        name='Тест 🗂'
        parent=request(0x100c,storage,root_id,payload=info(name,0,True))[1][-1]
        assert (sd/name).is_dir()
        assert request(0x1008,parent)[0][52:].startswith(string(name))
        for i,size in enumerate((0,1,500,512,block-12,block,block+817,4*block)):
            path=f'Файл {i}.bin'
            content=(bytes(range(256))*(1+size//256))[:size]
            if i%2:
                props=pack('<IIHH',1,0,0xdc07,0xffff)+string(path)
                handle=request(0x9808,storage,parent,0x3000,0,size,payload=props)[1][-1]
            else:
                handle=request(0x100c,storage,parent,payload=info(path,size),split=True)[1][-1]
            request(0x100d,payload=content,split=i in (1,5))
            assert (sd/name/path).read_bytes()==content
            assert request(0x1009,handle)[0]==content
            assert request(0x9803,handle,0xdc04)[0]==pack('<Q',size)
            if size>=500:
                assert request(0x101b,handle,23,49)==(content[23:72],(49,))
                assert request(0x95c1,handle,23,0,49)==(content[23:72],(49,))
        assert request(0x1006,storage,0,parent)[1]==(8,)
        assert unpack_from('<I',request(0x1007,storage,0,parent)[0])[0]==8
        assert string(path) in request(0x9805,handle,0,root_id,0,0)[0]
        for key in (0xdc01,0xdc02,0xdc03,0xdc04,0xdc07,0xdc09,0xdc0b,0xdc41,0xdc44):
            request(0x9802,key,0x3000)
        request(0x100c,storage,parent,payload=info(path,7),response=0x200e)
        assert (sd/name/path).read_bytes()==content
        for bad in ['../x','.hide','sub/dir','a:b','x\\y','..']:
            request(0x100c,storage,parent,payload=info(bad,7),response=0x201d)
        request(0x1003)
        request(0x1002,2)
        assert unpack_from('<I',request(0x1007,storage,0,0)[0])[0]==11
        request(0x1003)
        many=sd/'many'
        many.mkdir()
        for index in range(1800):
            (many/f"file-{index:05}.txt").touch()
        request(0x1002,3)
        props=request(0x9805,root_id,0,root_id,0,0)[0]
        assert len(props)>block and unpack_from('<I',props)[0]==1812*9
        request(0x100c,storage,0,payload=info('interrupted',len(content)))
        request(0x100d,payload=content,disconnect=True)
        assert not proc.wait(5)
        assert not (sd/'interrupted').exists() and not list(sd.glob('*.part'))
    print('PASS MTP host fixture: session, storage, UTF-16, folders, both upload forms, packet boundaries, full and partial downloads, properties, collisions and interrupted upload')
