#!/usr/bin/env python3
#
#       The UART : BASIC opens it, sends a line (and a line feed, as its file is over 127), and sends back what it receives, one higher. A program then does the
#       same through the registers, at 19200 baud. Run it from anywhere, once build/c65 is built.
#
import os, socket, subprocess, sys, tempfile, time

HERE = os.path.dirname(os.path.abspath(__file__))
PROGRAM = os.path.normpath(os.path.join(HERE, "../../build/c65"))
QUIET = dict(os.environ, SDL_VIDEODRIVER = "dummy", SDL_AUDIODRIVER = "dummy")
SENT = bytes([65, 66, 13, 200, 1])
BASIC = ('10 open 128,2,2,chr$(14)\\n20 print#128,"hello"\\n30 get#128,a$:if a$="" then 30\\n'
         '40 print#128,chr$(asc(a$)+1);:goto 30\\nrun\\n')
#
#       SEI, 19200 baud, on ; HELLO, each once there is room ; then each that arrives, one higher. Interrupts are off, as the
#       KERNAL's look after the UART too.
#
CODE = [0x78, 0xA9, 22, 0x8D, 0x03, 0xD6, 0xA9, 0, 0x8D, 0x04, 0xD6, 0xA9, 0xC0, 0x8D, 0x02, 0xD6, 0xA2, 0,
        0x2C, 0x01, 0xD6, 0x50, 0xFB, 0xBD, 0x3A, 0x18, 0xF0, 6, 0x8D, 0x00, 0xD6, 0xE8, 0xD0, 0xF0,
        0xAD, 0x01, 0xD6, 0x4A, 0x90, 0xFA, 0xAC, 0x00, 0xD6, 0xC8, 0x2C, 0x01, 0xD6, 0x50, 0xFB, 0x8C, 0x00, 0xD6, 0x4C, 0x22, 0x18,
        0, 0, 0, *b"HELLO", 0]
REGISTERS = "".join("{0} data {1}\\n".format(10 + i, ",".join(str(b) for b in CODE[i:i + 16])) for i in range(0, len(CODE), 16)) + \
            '100 bank 128:for i=0 to {0}:read a:poke dec("1800")+i,a:next:sys dec("1800")\\nrun\\n'.format(len(CODE) - 1)
failed = 0

def Receive(s, count):
    got = b""
    end = time.time() + 20
    while len(got) < count and time.time() < end:
        try: got += s.recv(100)
        except socket.timeout: pass
    return got

for name, text, hello in (("BASIC", BASIC, b"HELLO\r\n"), ("The registers", REGISTERS, b"HELLO")):
    with tempfile.TemporaryDirectory() as tmp:
        p = subprocess.Popen([PROGRAM, "-storage", tmp, "-headless", "-c65", "-speed", "4", "-uart", "-type", text], env = QUIET,
                             stdout = subprocess.DEVNULL, stderr = subprocess.DEVNULL)
        try:
            for _ in range(50):
                try: s = socket.create_connection(("127.0.0.1", 6511), 1);break
                except OSError: time.sleep(0.1)
            s.settimeout(0.5)
            first = Receive(s, len(hello))
            back = b""
            for b in SENT: s.sendall(bytes([b]));back += Receive(s, 1)
            s.close()
        finally: p.terminate();p.wait()
        right = first == hello and back == bytes(b + 1 for b in SENT)
        print("{0:<14} : {1}".format(name, "right" if right else "WRONG {0} {1}".format(first, back)))
        failed += not right
sys.exit(1 if failed else 0)
