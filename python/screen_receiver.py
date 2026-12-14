#!/usr/bin/env python3
import socket, struct, sys, time, datetime, os
from PIL import Image, ImageTk
import tkinter as tk

PORT = int(sys.argv[1]) if len(sys.argv) > 1 else 5501
TITLE = sys.argv[2] if len(sys.argv) > 2 else 'LanClt Real Screen'
HDR = struct.Struct('<4sIHHIHH')
CHUNK = 60000
frames = {}
last_id = -1
count = 0
log_path = rf'C:\temp\screen_receiver_{PORT}.log'
frame_path = rf'C:\temp\screen_frame_{PORT}.png'

def log(msg):
    print(msg, flush=True)
    with open(log_path, 'a', encoding='utf-8') as f:
        f.write(msg + '\n')

s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
s.bind(('0.0.0.0', PORT))
s.settimeout(0.05)
log(f'[receiver] listening UDP {PORT}')

root = tk.Tk()
root.title(TITLE)
canvas = tk.Label(root)
canvas.pack()
status = tk.StringVar()
tk.Label(root, textvariable=status).pack()
photo = None

def poll():
    global photo, last_id, count
    try:
        while True:
            data, addr = s.recvfrom(65535)
            if len(data) < HDR.size:
                continue
            magic, fid, idx, cnt, total, w, h = HDR.unpack_from(data)
            if magic != b'SXR1':
                continue
            payload = data[HDR.size:]
            key = (fid, addr)
            ent = frames.get(key)
            if ent is None:
                ent = {'cnt': cnt, 'total': total, 'w': w, 'h': h, 'chunks': {}, 'ts': time.time()}
                frames[key] = ent
            ent['chunks'][idx] = payload
            if len(ent['chunks']) == cnt:
                blob = b''.join(ent['chunks'][i] for i in range(cnt))
                if len(blob) == total:
                    img = Image.frombytes('RGB', (w, h), blob, 'raw', 'BGR')
                    img.save(frame_path)
                    show = img.resize((w*2, h*2))
                    photo = ImageTk.PhotoImage(show)
                    canvas.configure(image=photo)
                    count += 1
                    last_id = fid
                    status.set(f'frame={fid} size={w}x{h} frames={count} from={addr[0]}')
                    log(f'[receiver] frame={fid} size={w}x{h} bytes={len(blob)} from={addr}')
                del frames[key]
            # drop stale incomplete frames
            if len(frames) > 64:
                now = time.time()
                for k in list(frames):
                    if now - frames[k]['ts'] > 3:
                        del frames[k]
    except socket.timeout:
        pass
    except Exception as e:
        log(f'[receiver] error: {e}')
    root.after(30, poll)

root.after(50, poll)
root.mainloop()
