#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      basic.py
#       Purpose :   Turn a BASIC program, as text, into a C65 PRG file.
#       Date :      11th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       basic.py <program.bas> <program.prg>
#
#       Lines are a line number and the statements, in lower case (shown as capitals on the
#       C65). Only the C64's keywords are known (BASIC 10 has them too, with the same
#       tokens) ; text in quotes, after REM, and in DATA, is left as it is. It is loaded at
#       $2001, BASIC 10's start.
#
# *******************************************************************************************
# *******************************************************************************************

import re,sys

KEYWORDS = ["end","for","next","data","input#","input","dim","read","let","goto","run","if",
            "restore","gosub","return","rem","stop","on","wait","load","save","verify","def",
            "poke","print#","print","cont","list","clr","cmd","sys","open","close","get","new",
            "tab(","to","fn","spc(","then","not","step","+","-","*","/","^","and","or",">","=",
            "<","sgn","int","abs","usr","fre","pos","sqr","rnd","log","exp","cos","sin","tan",
            "atn","peek","len","str$","val","asc","chr$","left$","right$","mid$","go"]

def Petscii(c):
    if "a" <= c <= "z":
        return ord(c.upper())                                                   # (Unshifted : capitals.)
    return ord(c)

def Tokenise(text):
    out = bytearray()
    i = 0
    inQuotes = inData = False
    while i < len(text):
        c = text[i]
        if c == '"':
            inQuotes = not inQuotes
        if inQuotes or inData:
            if inData and c == ":" and not inQuotes:
                inData = False
            out.append(Petscii(c))
            i += 1
            continue
        for n,word in sorted(enumerate(KEYWORDS),key = lambda k: -len(k[1])):
            if text.startswith(word,i):
                out.append(0x80 + n)
                i += len(word)
                if word == "rem":                                               # The rest of the line, as it is.
                    out.extend(Petscii(ch) for ch in text[i:])
                    return out
                if word == "data":
                    inData = True
                break
        else:
            out.append(Petscii(c))
            i += 1
    return out

def Convert(source):
    program = bytearray()
    address = 0x2001
    for line in source.splitlines():
        line = line.strip()
        if line == "":
            continue
        m = re.match(r"(\d+)\s*(.*)$",line)
        if m is None:
            raise SyntaxError("No line number : " + line)
        body = Tokenise(m.group(2)) + b"\x00"
        number = int(m.group(1))
        nextAddress = address + 4 + len(body)
        program += bytes([nextAddress & 0xFF,nextAddress >> 8,number & 0xFF,number >> 8]) + body
        address = nextAddress
    return bytes([0x01,0x20]) + program + b"\x00\x00"

if __name__ == "__main__":
    if len(sys.argv) != 3:
        print("basic.py <program.bas> <program.prg>")
        sys.exit(1)
    open(sys.argv[2],"wb").write(Convert(open(sys.argv[1]).read()))
