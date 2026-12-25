#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      control.py
#       Purpose :   Control the Cassette Vision emulator (on the board, or the runtime) from the PC
#       Date :      19th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       From the c65 emulator's. It talks to the control part (library/control) over the
#       board's USB-C port, or the runtime's TCP port (make run ARGS=-control). The board's
#       log is off while it does.
#
#       Files on the storage (SD card) can be listed, copied, renamed and deleted, a
#       cartridge copied there and run, the controls pressed, the screen saved, and the
#       CPU's registers, RAM and program read and changed.
#
#       Run with no arguments, or -h, for the commands. Needs pyserial for the board.
#
# *******************************************************************************************
# *******************************************************************************************

import argparse,os,re,socket,sys,time

DEFAULT_PORT = "COM3" if os.name == "nt" else "/dev/ttyACM0"
RUNTIME_PORT = "tcp:localhost:6565"
CHUNK = 4096                                                                    # Bytes a command carries

class ControlError(Exception):
    pass

# *******************************************************************************************
#
#                               The link to the board or runtime
#
# *******************************************************************************************

class Link:
    def __init__(self,port,verbose = False):
        self.verbose = verbose
        self.buffer = b""
        if port.startswith("tcp:"):
            host,number = port[4:].rsplit(":",1)
            try:
                self.socket = socket.create_connection((host,int(number)),timeout = 5)
            except OSError as e:
                raise ControlError("Can't connect to {0} : is the runtime running with -control ? ({1})".format(port,e))
            self.socket.setsockopt(socket.IPPROTO_TCP,socket.TCP_NODELAY,1)
            self.serial = None
        else:
            try:
                import serial
            except ImportError:
                raise ControlError("pyserial is needed for the board : pip install pyserial")
            try:
                self.serial = serial.Serial(port,115200,timeout = 0.1)
            except serial.SerialException as e:
                raise ControlError("Can't open {0} ({1})".format(port,e))
            self.socket = None
        self._Start()

    def _Send(self,data):
        if self.socket is not None:
            self.socket.sendall(data)
        else:
            self.serial.write(data)

    def _Receive(self):
        if self.socket is not None:
            self.socket.settimeout(0.1)
            try:
                data = self.socket.recv(65536)
                if data == b"":
                    raise ControlError("The connection was closed")
                return data
            except socket.timeout:
                return b""
        return self.serial.read(max(1,self.serial.in_waiting))

    def _ReadLine(self,timeout):
        end = time.time() + timeout
        while b"\n" not in self.buffer:
            if time.time() > end:
                raise ControlError("No reply")
            self.buffer += self._Receive()
        line,self.buffer = self.buffer.split(b"\n",1)
        return line.decode("latin-1").strip()

    #
    #       Start : HELLO, until it is answered, skipping any log text before it.
    #
    def _Start(self):
        for attempt in range(5):
            self._Send(b"\nHELLO\n")
            end = time.time() + 2
            while time.time() < end:
                try:
                    line = self._ReadLine(end - time.time())
                except ControlError:
                    break
                if line.startswith("OK CVCONTROL"):
                    time.sleep(0.05)                                            # Anything after it : discard.
                    self.buffer = b""
                    self._Receive()
                    return
        raise ControlError("No answer : is the emulator running (with -control in the runtime) ?")

    #
    #       Send a command, return the reply after OK (or raise its error).
    #
    def Command(self,*words,timeout = 10):
        text = " ".join(str(w) for w in words)
        if self.verbose:
            print(">",text[:100],file = sys.stderr)
        self._Send(text.encode("latin-1") + b"\n")
        reply = self._ReadLine(timeout)
        if self.verbose:
            print("<",reply[:100],file = sys.stderr)
        if reply.startswith("ERR"):
            raise ControlError("{0} : {1}".format(words[0],reply[4:]))
        if not reply.startswith("OK"):
            raise ControlError("{0} : strange reply {1}".format(words[0],reply[:40]))
        return reply[3:]

    def Close(self):
        try:
            self.Command("BYE",timeout = 2)
        except Exception:
            pass
        if self.socket is not None:
            self.socket.close()
        else:
            self.serial.close()

def Hex(data):
    return data.hex().upper() if len(data) > 0 else ""

def Name(name):
    return Hex(name.encode("latin-1"))

# *******************************************************************************************
#
#                                   Files on the storage
#
# *******************************************************************************************

class Storage:
    def __init__(self,link):
        self.link = link

    def List(self,directory = "/"):
        reply = self.link.Command("DIR",Name(directory) or "2F")
        entries = []
        for item in reply.split(",") if reply != "" else []:
            kind,size,name = item.split(":",2)
            name = bytes.fromhex(name).decode("latin-1")
            if name not in (".",".."):
                entries.append((name,kind == "D",int(size,16)))
        return sorted(entries,key = lambda e: (not e[1],e[0].lower()))

    def Read(self,name,offset,count):
        return bytes.fromhex(self.link.Command("READ",Name(name),"{0:X}".format(offset),"{0:X}".format(count)))

    def ReadAll(self,name,progress = None):
        data = b""
        while True:
            part = self.Read(name,len(data),CHUNK)
            data += part
            if progress:
                progress(len(data))
            if len(part) < CHUNK:
                return data

    def Write(self,name,offset,data):
        self.link.Command("WRITE",Name(name),"{0:X}".format(offset),Hex(data))

    def WriteAll(self,name,data,progress = None):
        self.link.Command("CREATE",Name(name))
        for offset in range(0,len(data),CHUNK):
            self.Write(name,offset,data[offset:offset+CHUNK])
            if progress:
                progress(offset + len(data[offset:offset+CHUNK]))

    def Delete(self,name):
        self.link.Command("DELETE",Name(name))

    def Rename(self,old,new):
        self.link.Command("RENAME",Name(old),Name(new))

    def MakeDirectory(self,name):
        self.link.Command("MKDIR",Name(name))

    def Exists(self,name):
        directory,_,leaf = name.rstrip("/").rpartition("/")
        return any(e[0] == leaf for e in self.List(directory or "/"))

# *******************************************************************************************
#
#                                        Commands
#
# *******************************************************************************************

CONTROLS = { "start":0,"select":1,"aux":2,"l1l":3,"l1r":4,"l2l":5,"l2r":6,
             "p1":7,"p2":8,"p3":9,"p4":10,"gun":11 }
REGISTERS = ["A1","A2","A3","A4","H","L","X4","L'","PC","STB","MODE","SKIP","S0","S1","S2","VC","HC"]

HELP = """commands :
  ls [dir]                      list the storage
  get <file> [local]            copy a file from the storage
  put <local> [file]            copy a file to the storage
  rm <file>    mkdir <dir>    mv <old> <new>
  run <local.cvc>               copy a cartridge to the storage (carts/) and run it
  load <file>                   run a cartridge already on the storage
  cart                          the cartridge running
  press <control> [frames]      press and let go (default 6 frames) : start select aux
                                l1l l1r l2l l2r p1 p2 p3 p4 gun
  hold <control> ...            hold controls down (hold : let all go)
  slide <1-5|0>   dial <1-4> <0-125>   aim <dot> <row>
  status    regs    setreg <reg> <hex>    reset    pause    resume
  ram [address] [count]         RAM, in hex   (poke <address> <hex bytes>)
  rom <address> [count]         program words, disassembled with bin/cvdis's table if built
  shot <local.png|.ppm>         the display (via a file on the storage)
  wait <frames>                 wait a while (frames of 1/60s)
"""

def Number(text):
    text = text.strip()
    if text.startswith("$"): return int(text[1:],16)
    if text.lower().startswith("0x"): return int(text,16)
    return int(text)

class Controller:
    def __init__(self,link):
        self.link = link
        self.storage = Storage(link)

    def Command(self,*words):
        return self.link.Command(*words)

    def Hold(self,names):
        mask = 0
        for n in names:
            if n.lower() not in CONTROLS:
                raise ControlError("no control called " + n)
            mask |= 1 << CONTROLS[n.lower()]
        self.Command("HOLD","{0:X}".format(mask))

    def Press(self,name,frames = 6):
        self.Hold([name])
        time.sleep(frames / 60)
        self.Hold([])
        time.sleep(2 / 60)

    def Registers(self):
        values = [int(v,16) for v in self.Command("REGS").split()]
        return dict(zip(REGISTERS,values))

    def Ram(self,address = 0,count = 128):
        return bytes.fromhex(self.Command("PEEK","{0:X}".format(address),"{0:X}".format(count)))

    def Rom(self,address,count):
        text = self.Command("ROM","{0:X}".format(address),"{0:X}".format(count))
        return [int(text[i:i + 3],16) for i in range(0,len(text),3)]

    def Shot(self,local):
        remote = "cvshot.ppm"
        self.Command("SHOT",Name(remote))
        data = self.storage.ReadAll(remote)
        self.storage.Delete(remote)
        if local.lower().endswith(".ppm"):
            open(local,"wb").write(data)
        else:
            try:
                from PIL import Image
            except ImportError:
                raise ControlError("Pillow is needed for anything but .ppm")
            import io
            Image.open(io.BytesIO(data)).save(local)

def Run(c,words):
    w = words[0].lower()
    a = words[1:]
    if w == "ls":
        for name,isDir,size in c.storage.List(a[0] if a else "/"):
            print("{0:>8}  {1}".format("<dir>" if isDir else size,name + ("/" if isDir else "")))
    elif w == "get":
        data = c.storage.ReadAll(a[0])
        open(a[1] if len(a) > 1 else os.path.basename(a[0]),"wb").write(data)
    elif w == "put":
        c.storage.WriteAll(a[1] if len(a) > 1 else os.path.basename(a[0]),open(a[0],"rb").read())
    elif w == "rm": c.storage.Delete(a[0])
    elif w == "mkdir": c.storage.MakeDirectory(a[0])
    elif w == "mv": c.storage.Rename(a[0],a[1])
    elif w == "run":
        if not c.storage.Exists("carts"):
            c.storage.MakeDirectory("carts")
        remote = "carts/" + os.path.basename(a[0])
        c.storage.WriteAll(remote,open(a[0],"rb").read())
        c.Command("LOAD",Name(remote))
    elif w == "load": c.Command("LOAD",Name(a[0]))
    elif w == "cart": print(bytes.fromhex(c.Command("CART")).decode("latin-1"))
    elif w == "press": c.Press(a[0],int(a[1]) if len(a) > 1 else 6)
    elif w == "hold": c.Hold(a)
    elif w == "slide": c.Command("SLIDE","{0:X}".format(Number(a[0])))
    elif w == "dial": c.Command("DIAL","{0:X}".format(Number(a[0])),"{0:X}".format(Number(a[1])))
    elif w == "aim": c.Command("AIM","{0:X}".format(Number(a[0])),"{0:X}".format(Number(a[1])))
    elif w == "status":
        paused,loaded,frames,cycles = c.Command("STATUS").split()
        print("paused {0}  loaded {1}  frames {2}  cycles {3}".format(paused,loaded,int(frames,16),int(cycles,16)))
    elif w == "regs":
        print("  ".join("{0}:{1:X}".format(k,v) for k,v in c.Registers().items()))
    elif w == "setreg": c.Command("SETREG",a[0],"{0:X}".format(Number(a[1])))
    elif w == "ram":
        start = Number(a[0]) if a else 0
        data = c.Ram(start,Number(a[1]) if len(a) > 1 else 128 - start)
        for i in range(0,len(data),16):
            print("{0:02X}  {1}".format(start + i," ".join(data[j:j + 4].hex().upper() for j in range(i,min(i + 16,len(data)),4))))
    elif w == "poke": c.Command("POKE","{0:X}".format(Number(a[0])),"".join(a[1:]).replace("$",""))
    elif w == "rom":
        start = Number(a[0])
        for i,word in enumerate(c.Rom(start,Number(a[1]) if len(a) > 1 else 16)):
            print("{0:03X}  {1:03X}".format(start + i,word))
    elif w == "shot": c.Shot(a[0])
    elif w == "reset": c.Command("RESET")
    elif w == "pause": c.Command("PAUSE")
    elif w == "resume": c.Command("RESUME")
    elif w == "wait": time.sleep(Number(a[0]) / 60)
    else:
        raise ControlError("unknown command " + words[0])

def Main():
    parser = argparse.ArgumentParser(description = "Control the Cassette Vision emulator.",epilog = HELP,
                                     formatter_class = argparse.RawDescriptionHelpFormatter)
    parser.add_argument("-p","--port",default = None,help = "serial port, or tcp:host:port ({0} ; -r for the runtime)".format(DEFAULT_PORT))
    parser.add_argument("-r","--runtime",action = "store_true",help = "the runtime ({0})".format(RUNTIME_PORT))
    parser.add_argument("-v","--verbose",action = "store_true",help = "show the commands sent")
    parser.add_argument("words",nargs = "*",help = "a command ; several can be given, separated by ,")
    args = parser.parse_args()
    if not args.words:
        parser.print_help()
        return 0
    port = args.port or (RUNTIME_PORT if args.runtime else DEFAULT_PORT)
    commands,current = [],[]
    for word in args.words:
        if word == ",":
            if current: commands.append(current)
            current = []
        else:
            current.append(word)
    if current: commands.append(current)
    try:
        link = Link(port,args.verbose)
        try:
            c = Controller(link)
            for words in commands:
                Run(c,words)
        finally:
            link.Close()
    except (ControlError,OSError,IndexError,ValueError) as e:
        print("control.py :",e,file = sys.stderr)
        return 1
    return 0

if __name__ == "__main__":
    sys.exit(Main())
