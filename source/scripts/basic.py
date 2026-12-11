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
#       Turns a BASIC program written as text (a .txt or .bas file, in any editor) into a PRG
#       file the C65 can DLOAD and RUN, as if it had been typed in.
#
#       basic.py program.txt                    makes program.prg
#       basic.py program.txt -o game.prg        names it
#       basic.py program.txt --c64              a C64 program : C64 BASIC's keywords only,
#                                               loaded at $0801 (for GO64)
#
#       Each line is a line number, then the statements, as they would be typed. Keywords
#       can be in either case ; there are no spaces needed between them. All of BASIC 10's
#       are known : the C64's (the same tokens), and the C65's own, one byte ($CC-$FD) or two
#       ($CE or $FE, then one), from the C65 specification's table. They are matched longest
#       first, so DLOAD is DLOAD, not D LOAD. Text in quotes, after REM, and in DATA is kept
#       as it is.
#
#       Letters : the C65 starts in upper case, where an unshifted letter shows as a
#       capital, and a shifted one as a graphic. So lower case in the text is unshifted
#       (capitals on the screen), and capitals are shifted ; unless the file has no lower
#       case letters at all (a listing typed in capitals), when capitals are unshifted.
#
#       Codes in braces, in quotes, are PETSCII control codes, as in printed listings :
#       {clr} {home} {up} {down} {left} {right} {rvs on} {rvs off} {del} {inst} {return}
#       {f1}-{f8}, the colours {blk} {wht} {red} {cyn} {pur} {grn} {blu} {yel} {orng} {brn}
#       {lred} {gry1} {gry2} {lgrn} {lblu} {gry3}, and any byte : {147} or {$93}. A code
#       can be repeated : {down*5} or {5 down}.
#
#       Lines may be in any order : they are sorted. Blank lines, and lines starting with
#       # or ; (comments for the text file only) are skipped.
#
# *******************************************************************************************
# *******************************************************************************************

import argparse,os,re,sys

KEYWORDS = ["end","for","next","data","input#","input","dim","read","let","goto","run","if",
            "restore","gosub","return","rem","stop","on","wait","load","save","verify","def",
            "poke","print#","print","cont","list","clr","cmd","sys","open","close","get","new",
            "tab(","to","fn","spc(","then","not","step","+","-","*","/","^","and","or",">","=",
            "<","sgn","int","abs","usr","fre","pos","sqr","rnd","log","exp","cos","sin","tan",
            "atn","peek","len","str$","val","asc","chr$","left$","right$","mid$","go"]

#
#       BASIC 10's own keywords, from $CC.
#
KEYWORDS10 = {
    "rgr":[0xCC],"rclr":[0xCD],"joy":[0xCF],"rdot":[0xD0],"dec":[0xD1],"hex$":[0xD2],
    "err$":[0xD3],"instr":[0xD4],"else":[0xD5],"resume":[0xD6],"trap":[0xD7],"tron":[0xD8],
    "troff":[0xD9],"sound":[0xDA],"vol":[0xDB],"auto":[0xDC],"pudef":[0xDD],"graphic":[0xDE],
    "paint":[0xDF],"char":[0xE0],"box":[0xE1],"circle":[0xE2],"paste":[0xE3],"cut":[0xE4],
    "line":[0xE5],"locate":[0xE6],"color":[0xE7],"scnclr":[0xE8],"scale":[0xE9],"help":[0xEA],
    "do":[0xEB],"loop":[0xEC],"while":[0xED],"dir":[0xEE],"dsave":[0xEF],"dload":[0xF0],
    "header":[0xF1],"scratch":[0xF2],"collect":[0xF3],"copy":[0xF4],"rename":[0xF5],
    "backup":[0xF6],"delete":[0xF7],"renumber":[0xF8],"key":[0xF9],"monitor":[0xFA],
    "using":[0xFB],"until":[0xFC],"exit":[0xFD],
    "pot":[0xCE,0x02],"bump":[0xCE,0x03],"lpen":[0xCE,0x04],"rsppos":[0xCE,0x05],
    "rsprite":[0xCE,0x06],"rspcolor":[0xCE,0x07],"xor":[0xCE,0x08],"rwindow":[0xCE,0x09],
    "pointer":[0xCE,0x0A],
    "bank":[0xFE,0x02],"filter":[0xFE,0x03],"play":[0xFE,0x04],"tempo":[0xFE,0x05],
    "movspr":[0xFE,0x06],"sprite":[0xFE,0x07],"sprcolor":[0xFE,0x08],"rreg":[0xFE,0x09],
    "envelope":[0xFE,0x0A],"sleep":[0xFE,0x0B],"catalog":[0xFE,0x0C],"dopen":[0xFE,0x0D],
    "append":[0xFE,0x0E],"dclose":[0xFE,0x0F],"bsave":[0xFE,0x10],"bload":[0xFE,0x11],
    "record":[0xFE,0x12],"concat":[0xFE,0x13],"dverify":[0xFE,0x14],"dclear":[0xFE,0x15],
    "sprsav":[0xFE,0x16],"collision":[0xFE,0x17],"begin":[0xFE,0x18],"bend":[0xFE,0x19],
    "window":[0xFE,0x1A],"boot":[0xFE,0x1B],"width":[0xFE,0x1C],"sprdef":[0xFE,0x1D],
    "quit":[0xFE,0x1E],"dma":[0xFE,0x23],"off":[0xFE,0x24],"fast":[0xFE,0x25],
    "slow":[0xFE,0x26],"type":[0xFE,0x27],"bverify":[0xFE,0x28],"erase":[0xFE,0x2A],
    "find":[0xFE,0x2B],"change":[0xFE,0x2C],"set":[0xFE,0x2D],"screen":[0xFE,0x2E],
    "polygon":[0xFE,0x2F],"ellipse":[0xFE,0x30],"viewport":[0xFE,0x31],"gcopy":[0xFE,0x32],
    "pen":[0xFE,0x33],"palette":[0xFE,0x34],"dmode":[0xFE,0x35],"dpat":[0xFE,0x36],
    "pic":[0xFE,0x37],"genlock":[0xFE,0x38],"foreground":[0xFE,0x39],
    "background":[0xFE,0x3B],"border":[0xFE,0x3C],"highlight":[0xFE,0x3D],
    "mouse":[0xFE,0x3E],"rmouse":[0xFE,0x3F],"disk":[0xFE,0x40]
}

#
#       All of them, word and token, longest first.
#
def Tokens(c64):
    words = [(w,[0x80 + n]) for n,w in enumerate(KEYWORDS)]
    if not c64:
        words += list(KEYWORDS10.items())
    return sorted(words,key = lambda k: -len(k[0]))

#
#       PETSCII control codes, by name.
#
CODES = {
    "clr":0x93,"home":0x13,"up":0x91,"down":0x11,"left":0x9D,"right":0x1D,"rvs on":0x12,
    "rvs off":0x92,"rvson":0x12,"rvsoff":0x92,"del":0x14,"inst":0x94,"return":0x0D,
    "f1":0x85,"f2":0x89,"f3":0x86,"f4":0x8A,"f5":0x87,"f6":0x8B,"f7":0x88,"f8":0x8C,
    "blk":0x90,"wht":0x05,"red":0x1C,"cyn":0x9F,"pur":0x9C,"grn":0x1E,"blu":0x1F,"yel":0x9E,
    "orng":0x81,"brn":0x95,"lred":0x96,"gry1":0x97,"gry2":0x98,"lgrn":0x99,"lblu":0x9A,
    "gry3":0x9B,"stop":0x03,"esc":0x1B,"tab":0x09,"help":0x1F
}

class BasicError(Exception):
    pass

class Converter:
    def __init__(self,c64 = False,capitals = False):
        self.tokens = Tokens(c64)
        self.capitals = capitals                                                # (The file is all capitals.)

    #
    #       A character, as PETSCII.
    #
    def Petscii(self,c):
        if "a" <= c <= "z":
            return ord(c.upper())                                               # Unshifted : capitals on screen.
        if "A" <= c <= "Z":
            return ord(c) if self.capitals else ord(c) + 0x80                   # Shifted, unless all capitals.
        if c == "£":
            return 0x5C
        if ord(c) > 0xFF:
            raise BasicError("can't be typed : " + c)
        return ord(c)

    #
    #       A {code} : its bytes.
    #
    def Code(self,name):
        name = name.strip().lower()
        count = 1
        m = re.match(r"^(.*?)\s*\*\s*(\d+)$",name) or re.match(r"^(\d+)\s+(\D.*)$",name)
        if m is not None:
            a,b = m.group(1),m.group(2)
            name,count = (a,int(b)) if b.isdigit() else (b,int(a))
        if name in CODES:
            byte = CODES[name]
        elif re.match(r"^\$[0-9a-f]{1,2}$",name):
            byte = int(name[1:],16)
        elif re.match(r"^\d{1,3}$",name) and int(name) < 256:
            byte = int(name)
        else:
            raise BasicError("unknown code {" + name + "}")
        return [byte] * count

    #
    #       A line's statements, tokenised.
    #
    def Tokenise(self,text):
        out = bytearray()
        i = 0
        inQuotes = inData = False
        lower = text.lower()                                                    # (Keywords in either case.)
        while i < len(text):
            c = text[i]
            if c == '"':
                inQuotes = not inQuotes
            if inQuotes and c == "{":                                           # A {code}
                end = text.find("}",i)
                if end < 0:
                    raise BasicError("{ without }")
                out.extend(self.Code(text[i+1:end]))
                i = end + 1
                continue
            if inQuotes or inData:
                if inData and c == ":" and not inQuotes:
                    inData = False
                out.append(self.Petscii(c))
                i += 1
                continue
            for word,token in self.tokens:
                if lower.startswith(word,i):
                    out.extend(token)
                    i += len(word)
                    if word == "rem":                                           # The rest of the line, as it is.
                        out.extend(self.Petscii(ch) for ch in text[i:])
                        return out
                    if word == "data":
                        inData = True
                    break
            else:
                out.append(self.Petscii(c.lower() if not inQuotes else c))      # (Names : as typed, unshifted.)
                i += 1
        if inQuotes:
            pass                                                                # (BASIC allows an unclosed quote.)
        return out

    #
    #       The whole program : PRG file bytes.
    #
    def Convert(self,source,address):
        lines = {}
        for n,line in enumerate(source.splitlines(),1):
            line = line.strip()
            if line == "" or line[0] in "#;":
                continue
            m = re.match(r"(\d+)\s*(.*)$",line)
            try:
                if m is None:
                    raise BasicError("no line number")
                number = int(m.group(1))
                if number > 63999:
                    raise BasicError("line number over 63999")
                if number in lines:
                    raise BasicError("line %d twice" % number)
                body = self.Tokenise(m.group(2))
                if len(body) > 250:
                    raise BasicError("too long : %d bytes (BASIC's limit is about 250)" % len(body))
            except BasicError as e:
                raise BasicError("line %d of the file (%s) : %s" % (n,line[:40],e))
            lines[number] = body
        program = bytearray()
        start = address
        for number in sorted(lines):
            body = lines[number] + b"\x00"
            nextAddress = address + 4 + len(body)
            program += bytes([nextAddress & 0xFF,nextAddress >> 8,number & 0xFF,number >> 8]) + body
            address = nextAddress
        return bytes([start & 0xFF,start >> 8]) + program + b"\x00\x00"

#
#       Convert source text : the PRG file's bytes. (As used by makedisk and the Makefiles.)
#
def Convert(source,c64 = False):
    program = [l for l in source.splitlines() if l.strip()[:1] not in ("#",";")]    # (Not the comments,
    program = re.sub(r"\{[^}]*\}","","\n".join(program))                          # nor the {codes}.)
    capitals = not any("a" <= c <= "z" for c in program)
    return Converter(c64,capitals).Convert(source,0x0801 if c64 else 0x2001)

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description = "Turn a BASIC program written as text into a C65 PRG file.")
    parser.add_argument("source",help = "the program, as text")
    parser.add_argument("output",nargs = "?",help = "the PRG file (the source's name, .prg, if not given)")
    parser.add_argument("-o","--output",dest = "outputOption",help = "the PRG file")
    parser.add_argument("--c64",action = "store_true",help = "a C64 program : C64 keywords, loaded at $0801")
    args = parser.parse_args()
    output = args.outputOption or args.output or os.path.splitext(args.source)[0] + ".prg"
    try:
        source = open(args.source,encoding = "utf-8").read()
        data = Convert(source,args.c64)
    except (OSError,UnicodeDecodeError,BasicError) as e:
        print("basic.py : " + str(e),file = sys.stderr)
        sys.exit(1)
    open(output,"wb").write(data)
    print("%s : %d bytes, $%04X-$%04X" % (output,len(data) - 2,data[0] | (data[1] << 8),(data[0] | (data[1] << 8)) + len(data) - 3))
