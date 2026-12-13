#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
LanStar 教师端 UDP 监听器 (5060)
接收 LanClt 主动上报的包，解析头结构并回应，验证双向通信。
"""
import socket, struct, time, sys, datetime

PORT = int(sys.argv[1]) if len(sys.argv) > 1 else 5060
HOST = "0.0.0.0"

def hexdump(b, limit=96):
    n = min(len(b), limit)
    return ' '.join('%02X' % x for x in b[:n])

def main():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    try:
        s.bind((HOST, PORT))
    except Exception as e:
        print("[ERR] bind %d failed: %s" % (PORT, e)); return
    s.settimeout(1.0)
    print("[teacher] listening UDP %s:%d" % (HOST, PORT))
    print("[teacher] waiting for LanClt packets ... (30s)")
    deadline = time.time() + 30
    count = 0
    while time.time() < deadline:
        try:
            data, addr = s.recvfrom(65535)
        except socket.timeout:
            continue
        except Exception as e:
            print("[ERR] recv: %s" % e); break
        count += 1
        ts = datetime.datetime.now().strftime("%H:%M:%S.%f")[:-3]
        print("\n[%s] #%d  %d bytes from %s:%d" % (ts, count, len(data), addr[0], addr[1]))
        if len(data) >= 0x60:
            dw = struct.unpack_from("<%dI" % (min(len(data), 0x60)//4), data, 0)
            print("        dw[0]=%d  dw[1]=%d  dw[2]=%d  dw[3]=%d" % (dw[0], dw[1], dw[2], dw[3]))
            print("        dw[0x24/4(=9)]=%d  dw[22]=%d  dw[23]=%d" % (dw[9] if len(dw) > 9 else -1,
                                                                     dw[22] if len(dw) > 22 else -1,
                                                                     dw[23] if len(dw) > 23 else -1))
            # 尾部字符串（COMM_* 消息体可能在此）
            body = data[0x5C:]
            printable = ''.join(chr(c) if 32 <= c < 127 else '.' for c in body[:80])
            print("        body@0x5C: %s" % printable)
        print("        hdr: %s" % hexdump(data))
    print("\n=== total packets: %d ===" % count)
    s.close()

if __name__ == "__main__":
    main()
