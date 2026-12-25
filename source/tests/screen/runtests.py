#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      runtests.py
#       Purpose :   Run cartridges with the controls pressed at random, and check what they did.
#       Date :      25th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 runtests.py [-e <emulator>] [-u]
#
#       expected.txt has a line for each run : a cartridge, the seed for -random, and the SHA-1 of the RAM
#       and registers and of the picture after 3000 frames. A cartridge is looked for in disks/carts and
#       source/samples, and is left out if it isn't there, as the games aren't in the repository. -u writes
#       expected.txt again, when a change is meant to alter them.
#
#       The exit status is the number that failed.
#
# *******************************************************************************************
# *******************************************************************************************

import sys,os,glob,hashlib,subprocess,tempfile
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
EXPECTED = os.path.join(HERE,"expected.txt")
SEEDS = (1,22,333,4444)

def Find():                                                                     # Name -> file
    files = glob.glob(os.path.join(ROOT,"disks/carts/*.cvc")) + glob.glob(os.path.join(ROOT,"source/samples/*/*.cvc"))
    return { os.path.basename(f)[:-4]:f for f in files }

def RunOne(emulator,cartridge,seed):                                            # -> the two SHA-1s
    with tempfile.TemporaryDirectory(prefix = "cvtests") as storage:
        picture,memory = os.path.join(storage,"picture"),os.path.join(storage,"memory")
        subprocess.run([emulator,"-headless","-storage",storage,"-cart",cartridge,"-speed","0","-frames","3000","-random",str(seed),
                        "-screenshot",picture,"-dump",memory],check = True,capture_output = True,timeout = 100)
        return [hashlib.sha1(open(f,"rb").read()).hexdigest() for f in (memory,picture)]

def Main(args):
    emulator = args[args.index("-e") + 1] if "-e" in args else os.path.join(ROOT,"build","cassvision")
    files = Find()
    if "-u" in args: jobs = [(name,seed,None) for name in sorted(files) for seed in SEEDS]
    else: jobs = [(l.split()[0],int(l.split()[1]),l.split()[2:]) for l in open(EXPECTED) if not l.startswith("#")]
    there = [j for j in jobs if j[0] in files]
    with ThreadPoolExecutor(8) as pool: results = list(pool.map(lambda j: RunOne(emulator,files[j[0]],j[1]),there))
    if "-u" in args:
        with open(EXPECTED,"w") as f:
            f.write("# Cartridge, seed, the RAM and registers, the picture (runtests.py)\n")
            for (name,seed,_),r in zip(there,results): f.write("{0} {1} {2} {3}\n".format(name,seed,*r))
        return 0
    failed = 0
    for (name,seed,expected),r in zip(there,results):
        wrong = [what for what,a,b in zip(("memory","picture"),r,expected) if a != b]
        failed += 1 if wrong else 0
        if wrong: print("{0} {1} : the {2} differs".format(name,seed," and ".join(wrong)))
    print("{0} of {1} passed, {2} not there".format(len(there) - failed,len(there),len(jobs) - len(there)))
    return failed

if __name__ == "__main__": sys.exit(Main(sys.argv[1:]))
