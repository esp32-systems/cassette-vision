#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      control.py
#       Purpose :   Control the Cassette Vision emulator (on the board, or the runtime) from the PC.
#       Date :      19th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       It talks to the control part (components/control) over the board's USB-C port, or the
#       runtime's TCP port (make run ARGS=-control). The board's log is off while it does.
#       (From the C65 emulator's control.py.)
#
#       Files on the storage (SD card) can be listed, copied, renamed and deleted. A
#       cartridge can be put in, the machine reset, paused, run for some frames, its
#       controls held, its registers, RAM and program read, and the display saved.
#
#       Run with no arguments, or -h, for the commands. Needs pyserial for the board.
#
# *******************************************************************************************
# *******************************************************************************************

import argparse,os,socket,struct,sys,time,zlib

DEFAULT_PORT = "COM3" if os.name == "nt" else "/dev/ttyACM0"
RUNTIME_PORT = "tcp:localhost:6565"
CHUNK = 4096                                                                    # Bytes a command carries

CONTROLS = { "start":0x01,"select":0x02,"aux":0x04,"l1l":0x08,"l1r":0x10,"l2l":0x20,"l2r":0x40,  # HOLD's bits
             "p1":0x80,"p2":0x100,"p3":0x200,"p4":0x400,"gun":0x800 }
REGISTERS = ["A1","A2","A3","A4","H","L","X4","L2","PC","STB","MODE","SKIP","S0","S1","S2","VC","HC","FLS","FRS"]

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
        raise ControlError("The Cassette Vision does not answer : is the emulator running ?")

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

# *******************************************************************************************
#
#                                           Commands
#
# *******************************************************************************************

def Progress(name,total):
    if total < CHUNK * 4 or not sys.stderr.isatty():
        return None
    def show(done):
        print("\r{0} : {1}%".format(name,done * 100 // max(1,total)),end = "",file = sys.stderr)
        if done >= total:
            print(file = sys.stderr)
    return show

def Number(text):
    text = text.strip().lower()
    if text.startswith("$"):
        return int(text[1:],16)
    if text.startswith("0x"):
        return int(text[2:],16)
    if text.startswith("#"):
        return int(text[1:])
    return int(text,16)

def Controls(text):                                                             # "l1l+p1" -> bits ; "none" 0
    bits = 0
    for name in text.lower().split("+"):
        if name in ("","none"):
            continue
        if name not in CONTROLS:
            raise ControlError("No control {0} : {1}".format(name," ".join(CONTROLS)))
        bits |= CONTROLS[name]
    return bits

def WaitFrames(link,timeout):                                                   # Until RUN's frames are done
    end = time.time() + timeout
    while int(link.Command("STATUS").split()[1],16) != 0:
        if time.time() > end:
            raise ControlError("The frames took too long")
        time.sleep(0.02)

#
#       Keys, by name, as their USB codes. SHIFT, CTRL, ALT and WIN are bits of a byte.
#
KEYS = { "return":0x28,"enter":0x28,"esc":0x29,"backspace":0x2A,"tab":0x2B,"space":0x2C,"-":0x2D,"=":0x2E,
         "[":0x2F,"]":0x30,"\\":0x31,";":0x33,"'":0x34,"`":0x35,",":0x36,".":0x37,"/":0x38,"caps":0x39,
         "print":0x46,"scroll":0x47,"pause":0x48,"insert":0x49,"home":0x4A,"pageup":0x4B,"delete":0x4C,
         "end":0x4D,"pagedown":0x4E,"right":0x4F,"left":0x50,"down":0x51,"up":0x52,"0":0x27 }
KEYS.update({ chr(97 + i):4 + i for i in range(26) })
KEYS.update({ chr(49 + i):0x1E + i for i in range(9) })
KEYS.update({ "f{0}".format(i + 1):0x3A + i for i in range(12) })
MODIFIERS = { "ctrl":0x01,"shift":0x02,"alt":0x04,"win":0x08,"rctrl":0x10,"rshift":0x20,"altgr":0x40 }

def PressKeys(link,text,seconds):                                               # Joined with +
    modifiers,codes = 0,[]
    for name in text.lower().split("+"):
        if name in MODIFIERS:
            modifiers |= MODIFIERS[name]
        elif name in KEYS:
            codes.append(KEYS[name])
        else:
            raise ControlError("No key {0} : {1}".format(name," ".join(list(MODIFIERS) + list(KEYS))))
    link.Command("KEYS","{0:X}".format(modifiers),*([Hex(bytes(codes))] if codes else []))
    time.sleep(seconds)
    link.Command("KEYS","0")

#
#       The display, as rows of red, green and blue bytes, and saved as a PNG.
#
def Picture(link):
    rows = []
    for y in range(720):
        reply = link.Command("LINE","{0:X}".format(y))
        if reply == "=":
            rows.append(rows[-1])
        else:
            rows.append(b"".join(bytes.fromhex(reply[i+3:i+9]) * int(reply[i:i+3],16) for i in range(0,len(reply),9)))
    return rows

def SavePNG(name,rows):
    def Chunk(kind,data):
        return struct.pack(">I",len(data)) + kind + data + struct.pack(">I",zlib.crc32(kind + data))
    with open(name,"wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + Chunk(b"IHDR",struct.pack(">IIBBBBB",len(rows[0]) // 3,len(rows),8,2,0,0,0)))
        f.write(Chunk(b"IDAT",zlib.compress(b"".join(b"\0" + r for r in rows))) + Chunk(b"IEND",b""))

FRAME_RATE = 1e6 / 16683                                                        # 59.94 frames a second

def Stats(link):                                                                # us, cycles, us busy, frames, drawn, memory
    return [int(v,16) for v in link.Command("STATS").split()]

def Tasks(link):                                                                # name : (core, us since the last time)
    reply = link.Command("TASKS")
    tasks = {}
    for item in reply.split(",") if reply != "" else []:
        name,core,us = item.split(":")
        tasks[name] = (int(core),int(us,16))
    return tasks

#
#       The main loop's parts, from two PROFILEs a time apart.
#
PARTS = [("machine","the CPU and the raster"),("video","drawing the lines that have changed"),
         ("frame","reading the controls"),("control","control.py's commands"),
         ("menu","the menu and the special keys"),("update","COMUpdate : USB and keyboard polling")]

def Profile(link):
    values = [int(v,16) for v in link.Command("PROFILE").split()]
    return values[0],values[1:]

def Measure(link,seconds,speed,cores):
    if link.Command("GETCART") == "":
        raise ControlError("No cartridge is in : cart <file> first")
    old = int(link.Command("SPEED"),16)
    paused = link.Command("STATUS").split()[0] == "1"
    link.Command("RESUME")
    link.Command("SPEED","{0:X}".format(speed))
    try:
        time.sleep(1)                                                           # (Settle.)
        a,p = Stats(link),Profile(link);Tasks(link)
        time.sleep(seconds)
        b,r = Stats(link),Profile(link);tasks = Tasks(link)
    finally:
        link.Command("SPEED","{0:X}".format(old))
        if paused:
            link.Command("PAUSE")
    us,cycles,busy,frames,drawn = [b[i] - a[i] for i in range(5)]
    print("{0} for {1:.1f} seconds".format("Flat out" if speed == 0 else "{0} times real speed".format(speed),us / 1e6))
    print("  Frames          : {0:.1f} a second ({1:.2f} times real speed), {2:.1f} of them drawn".format(
        frames * 1e6 / us,frames * 1e6 / us / FRAME_RATE,drawn * 1e6 / us))
    print("  The CPU         : {0:.3f}MHz".format((cycles & 0xFFFFFFFFFFFFFFFF) / us))
    print("  The machine     : {0:.1f}% of core 0, and of the rest, control, USB and waiting".format(busy * 100 / us))
    print("  Memory free     : {0}K on the chip".format(b[5] // 1024))
    if not cores:
        return
    for (short,long),x,y in zip(PARTS,p[1],r[1]):
        print("      {0:<10} {1:6.1f}%   {2}".format(short,(y - x) * 100 / (us * r[0] / 1e6),long))
    if not tasks:
        print("(The PC has no tasks.)")
    for core in (0,1,-1):
        for n in sorted((n for n in tasks if tasks[n][0] == core and tasks[n][1] * 1000 > us),key = lambda n: -tasks[n][1]):
            if n != "main":
                print("  {0:<15} : {1:<14} {2:5.1f}%".format("Core {0}".format(core) if core >= 0 else "Either core",
                      "idle" if n.startswith("IDLE") else n,tasks[n][1] * 100 / us))

def Main():
    parser = argparse.ArgumentParser(description = "Control the Cassette Vision emulator, on the board or in the runtime.",
        formatter_class = argparse.RawDescriptionHelpFormatter,
        epilog = """commands:
  ls [dir]                      list the storage (SD card)
  get <file> [local]            copy a file from the storage
  put <local> [file]            copy a file to the storage (a name ending / : into
                                that directory, so put *.bin carts/ copies them all)
  rm <file> ...                 delete files, or empty directories
  mv <old> <new>                rename a file
  mkdir <dir>                   make a directory

  play <local.cvc>              copy a cartridge to carts/ on the storage, and put it in
  cart [file]                   put a cartridge (on the storage) in, and reset ; with
                                no file, take it out ; cart ? shows which is in
  reset                         reset the console (the cartridge stays in)
  pause / resume                stop and start it
  run <frames>                  run that many frames (59.94 a second), then pause
  status                        paused or not, and the frame count
  hold <controls> [frames]      hold controls, joined with + : start select aux, l1l l1r l2l l2r
                                (the levers), p1 p2 p3 p4 (PUSH), gun (none : let go).
                                With frames, for that many ; without, until changed.
  course <1-5>                  the slide switch
  dial <1-4> [0-125]            hold a dial somewhere ; with no value, let it go
  aim [<dot> <row>]             point the gun (0-90, 0-59) ; alone, let it go
  regs [reg=value ...]          show the CPU's registers, or change them
                                (A1 A2 A3 A4 H L X4 L2 PC STB MODE)
  peek [address] [count]        show the RAM ($00-$7F)
  poke <address> <byte> ...     change it
  rom <address> [count]         words of the program (cvdis disassembles a cartridge)
  key <keys> ...                press keys, one after another. Those joined with + go
                                together (ctrl+f12) ; print is the menu's, scroll the debugger's
  menu                          what the menu shows, if it is open
  shot [local]                  save the display, as a PNG file (default shot.png), or a .ppm
  speed [n]                     show or set the speed : 1-16 times, 0 flat out
  bench [seconds]               run flat out for a time (default 10) : its speed. A
                                cartridge must be in.
  cores [seconds] [speed]       what each core, and each part of the main loop, is doing
                                (default 10 seconds, real speed)

addresses, bytes and registers are hex ($ or 0x may go before them, # for decimal). Other numbers
are decimal.""")
    parser.add_argument("--port",help = "the board's port (default {0}), or tcp:host:port".format(DEFAULT_PORT))
    parser.add_argument("-r","--runtime",action = "store_true",help = "the runtime, at " + RUNTIME_PORT)
    parser.add_argument("-t","--timeout",type = float,default = 60,help = "seconds to wait for run's frames")
    parser.add_argument("-v","--verbose",action = "store_true",help = "show the commands sent")
    parser.add_argument("command",nargs = argparse.REMAINDER)
    args = parser.parse_args()
    if not args.command:
        parser.print_help()
        return 0
    port = args.port or (RUNTIME_PORT if args.runtime else DEFAULT_PORT)
    link = Link(port,args.verbose)
    try:
        Run(link,Storage(link),args.command,args)
    finally:
        link.Close()
    return 0

def Need(words,low,high,usage):
    if not low <= len(words) <= high:
        raise ControlError("usage : " + usage)

def Run(link,storage,words,args):
    command,words = words[0].lower(),words[1:]
    if command == "ls":
        Need(words,0,1,"ls [dir]")
        for name,isDirectory,size in storage.List(words[0] if words else "/"):
            print("{0:>10}  {1}".format("<DIR>" if isDirectory else size,name + ("/" if isDirectory else "")))
    elif command == "get":
        Need(words,1,2,"get <file> [local]")
        local = words[1] if len(words) > 1 else os.path.basename(words[0])
        data = storage.ReadAll(words[0])
        open(local,"wb").write(data)
        print("{0} : {1} bytes".format(local,len(data)))
    elif command == "put":
        Need(words,1,999,"put <local> ... [file or dir/]")
        target = words[-1] if len(words) > 1 else ""
        files = words[:-1] if len(words) > 1 else words
        if len(files) > 1 and not target.endswith("/"):
            raise ControlError("usage : put <local> ... <dir/> (several files go into a directory)")
        for local in files:
            data = open(local,"rb").read()
            name = target + os.path.basename(local) if target == "" or target.endswith("/") else target
            storage.WriteAll(name,data,Progress(name,len(data)))
            print("{0} : {1} bytes".format(name,len(data)))
    elif command == "rm":
        Need(words,1,999,"rm <file> ...")
        for name in words:
            storage.Delete(name)
    elif command == "mv":
        Need(words,2,2,"mv <old> <new>")
        storage.Rename(words[0],words[1])
    elif command == "mkdir":
        Need(words,1,1,"mkdir <dir>")
        storage.MakeDirectory(words[0])
    elif command == "cart":
        Need(words,0,1,"cart [file]")
        if words and words[0] == "?":
            reply = link.Command("GETCART")
            print(bytes.fromhex(reply).decode("latin-1") if reply != "" else "(none)")
        elif words:
            link.Command("CART",Name(words[0]))
        else:
            link.Command("CART")
    elif command == "play":
        Need(words,1,1,"play <local.cvc>")
        data = open(words[0],"rb").read()
        name = "carts/" + os.path.basename(words[0])
        if "carts" not in [e[0] for e in storage.List("/")]:
            storage.MakeDirectory("carts")
        storage.WriteAll(name,data)
        link.Command("CART",Name(name))
    elif command == "reset":
        link.Command("RESET")
    elif command == "pause":
        link.Command("PAUSE")
    elif command == "resume":
        link.Command("RESUME")
    elif command == "run":
        Need(words,1,1,"run <frames>")
        link.Command("RUN","{0:X}".format(int(words[0])))
        WaitFrames(link,args.timeout)
    elif command == "status":
        paused,left,frame = link.Command("STATUS").split()
        print("{0}, frame {1}{2}".format("paused" if paused == "1" else "running",int(frame,16),
                                         ", {0} to run".format(int(left,16)) if int(left,16) else ""))
    elif command == "hold":
        Need(words,1,2,"hold <controls> [frames]")
        frames = int(words[1]) if len(words) > 1 else 0
        link.Command("HOLD","{0:X}".format(Controls(words[0])),"{0:X}".format(frames))
    elif command == "course":
        Need(words,1,1,"course <1-5>")
        link.Command("COURSE","{0:X}".format(int(words[0])))
    elif command == "dial":
        Need(words,1,2,"dial <1-4> [0-125]")
        link.Command("DIAL",*["{0:X}".format(int(w)) for w in words])
    elif command == "aim":
        Need(words,0,2,"aim [<dot> <row>]")
        link.Command("AIM",*["{0:X}".format(int(w)) for w in words])
    elif command == "regs":
        for setting in words:
            if "=" not in setting:
                raise ControlError("usage : regs [reg=value ...]")
            reg,value = setting.split("=",1)
            link.Command("SETREG",reg.upper(),"{0:X}".format(Number(value)))
        print("  ".join("{0}={1}".format(n,v) for n,v in zip(REGISTERS,link.Command("REGS").split())))
    elif command == "peek":
        Need(words,0,2,"peek [address] [count]")
        address = Number(words[0]) if words else 0
        count = Number(words[1]) if len(words) > 1 else 0x80 - address
        data = bytes.fromhex(link.Command("PEEK","{0:X}".format(address),"{0:X}".format(count)))
        for i in range(0,len(data),16):
            print("{0:02X}  {1}".format((address + i) & 0x7F," ".join(data[j:j+4].hex().upper() for j in range(i,min(i + 16,len(data)),4))))
    elif command == "poke":
        Need(words,2,999,"poke <address> <byte> ...")
        link.Command("POKE","{0:X}".format(Number(words[0])),Hex(bytes(Number(w) & 0x7F for w in words[1:])))
    elif command == "rom":
        Need(words,1,2,"rom <address> [count]")
        address,count = Number(words[0]),Number(words[1]) if len(words) > 1 else 0x40
        text = link.Command("ROM","{0:X}".format(address),"{0:X}".format(count))
        for i in range(0,count,8):
            print("{0:03X}  {1}".format(address + i," ".join(text[j*3:j*3+3] for j in range(i,min(i + 8,count)))))
    elif command == "speed":
        Need(words,0,1,"speed [n]")
        reply = link.Command("SPEED",*(["{0:X}".format(int(words[0]))] if words else []))
        n = int(reply,16)
        print("flat out" if n == 0 else "{0} times".format(n))
    elif command == "bench":
        Need(words,0,1,"bench [seconds]")
        Measure(link,float(words[0]) if words else 10,0,False)
    elif command == "cores":
        Need(words,0,2,"cores [seconds] [speed]")
        Measure(link,float(words[0]) if words else 10,int(words[1]) if len(words) > 1 else 1,True)
    elif command == "key":
        Need(words,1,999,"key <keys> ...")
        for keys in words:
            PressKeys(link,keys,0.08)
            time.sleep(0.04)
    elif command == "menu":
        Need(words,0,0,"menu")
        reply = link.Command("MENU").split()
        text = bytes.fromhex(reply[1]).decode("latin-1") if reply else ""
        for row in range(0,len(text),40):
            print((">" if row // 40 == int(reply[0],16) else " ") + text[row:row+40].rstrip())
        if not reply:
            print("It is shut")
    elif command == "shot":
        Need(words,0,1,"shot [local]")
        local = words[0] if words else "shot.png"
        rows = Picture(link)
        if local.lower().endswith(".ppm"):
            open(local,"wb").write(b"P6\n1280 720\n255\n" + b"".join(rows))
        else:
            SavePNG(local,rows)
        print(local)
    else:
        raise ControlError("Unknown command {0} (-h for the commands)".format(command))

if __name__ == "__main__":
    try:
        sys.exit(Main())
    except ControlError as e:
        print("Error :",e,file = sys.stderr)
        sys.exit(1)
    except (FileNotFoundError,PermissionError) as e:
        print("Error :",e,file = sys.stderr)
        sys.exit(1)
