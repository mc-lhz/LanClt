#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
向 LanClt 的 UDP 监听端口发送按 asm 还原的探测包。

包格式（来自 LanClt.exe 反汇编回调 sub_40E370 / sub_40E520 / sub_40EB10）：
  +0x00 DWORD  消息类型     (5040 要求==2; 5030 接受 1 或 2)
  +0x04 DWORD  目标屏幕IP   (须等于本机 IP, 127.0.0.1)
  +0x08 .. 0x20  保留
  +0x24 DWORD  用户索引 / ID
  +0x28 .. 0x50  保留
  +0x50 ..      消息体
最小长度 0x50 = 80 字节
"""
import socket, struct, sys, time

TARGET_IP = sys.argv[1] if len(sys.argv) > 1 else "127.0.0.1"
PORTS = [5040, 5030, 5300]

def ip2dw(ip):
    p = [int(x) for x in ip.split('.')]
    return p[0] | (p[1] << 8) | (p[2] << 16) | (p[3] << 24)

def build_packet(msg_type, dst_ip, uid=1, body=b""):
    buf = bytearray(0x50)
    struct.pack_into("<I", buf, 0x00, msg_type)
    struct.pack_into("<I", buf, 0x04, ip2dw(dst_ip))
    struct.pack_into("<I", buf, 0x24, uid)
    return bytes(buf) + body

def send(port, msg_type, dst_ip, uid=1, body=b"", label=""):
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
    s.settimeout(1.5)
    pkt = build_packet(msg_type, dst_ip, uid, body)
    try:
        s.sendto(pkt, (TARGET_IP, port))
        print("[send] -> %s:%d  type=%d dst=%s uid=%d len=%d %s"
              % (TARGET_IP, port, msg_type, dst_ip, uid, len(pkt), label))
    except Exception as e:
        print("[send] FAILED port=%d: %s" % (port, e))
        s.close()
        return None
    # 尝试收回应
    resp = None
    try:
        data, addr = s.recvfrom(65535)
        resp = (addr, data)
        print("        <- resp from %s: %d bytes  %s" % (addr, len(data), data[:48].hex()))
    except socket.timeout:
        print("        <- (no response)")
    except Exception as e:
        print("        <- recv error: %s" % e)
    s.close()
    return resp

def main():
    dw = ip2dw(TARGET_IP)
    print("=== probe LanClt  target=%s  ipdword=0x%08X ===\n" % (TARGET_IP, dw))

    # 5040 (m_ListenLogin) 明确要求 type==2
    send(5040, 2, TARGET_IP, 1, b"", "[login t=2]")
    time.sleep(0.4)

    # 5030 (m_ListenInit) 接受 1 或 2
    send(5030, 1, TARGET_IP, 1, b"", "[init t=1]")
    time.sleep(0.4)
    send(5030, 2, TARGET_IP, 1, b"", "[init t=2]")
    time.sleep(0.4)

    # 5300 (m_ListenComm) 若存在
    send(5300, 2, TARGET_IP, 1, b"", "[comm t=2]")

    print("\n=== done ===")

if __name__ == "__main__":
    main()
