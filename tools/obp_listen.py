#!/usr/bin/env python3
"""Subscribe without sending bytes to UART; print incoming stream as hex."""
import argparse
import socket
import time


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--host', default='10.0.0.10')
    parser.add_argument('--port', type=int, choices=(14444, 14445), default=14445)
    args = parser.parse_args()
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.connect((args.host, args.port))
        sock.settimeout(1)
        next_subscribe = 0
        try:
            while True:
                now = time.monotonic()
                if now >= next_subscribe:
                    sock.send(b'')
                    next_subscribe = now + 20
                try:
                    data = sock.recv(65535)
                    if data:
                        print(data.hex(' '), flush=True)
                except socket.timeout:
                    pass
        except KeyboardInterrupt:
            pass


if __name__ == '__main__':
    main()
