"""
Minimal CLI client for the m1_textmatch firmware (XDS110 "Application/User UART", 115200 8N1).
Every command is echoed by the firmware and ends with "Done" or "Error <n>"; asynchronous lines (M1, UDOP)
keep flowing meanwhile and are passed to an optional callback.
"""
import re
import time

import serial

DONE = re.compile(r'^(Done|Error -?\d+|.* is not recognized as a CLI command)')


class Board:
    def __init__(self, port, baud=115200, log=None):
        self.ser = serial.Serial(port, baud, timeout=0.05)
        self.buf = b''
        self.log = log                      # open text file: every received line, time-stamped

    def lines(self):
        self.buf += self.ser.read(8192)
        *done, self.buf = self.buf.split(b'\n')
        out = [l.decode(errors='replace').strip('\r ') for l in done]
        if self.log:
            t = time.time()
            for l in out:
                self.log.write(f'{t:.3f} {l}\n')
        return out

    def drain(self, seconds=0.3):
        t0, out = time.time(), []
        while time.time() - t0 < seconds:
            out += self.lines()
        return out

    def command(self, line, timeout=10.0, on_async=None):
        """send one CLI line; return the lines of its answer (up to and including Done / Error)"""
        if self.log:
            self.log.write(f'{time.time():.3f} >>> {line}\n')
        self.ser.write(line.strip().encode() + b'\n')
        t0, ans = time.time(), []
        while time.time() - t0 < timeout:
            for l in self.lines():
                if l.startswith(('M1 ', 'UDOP')) and on_async:
                    on_async(l)
                    continue
                ans.append(l)
                if DONE.match(l):
                    return ans
        raise TimeoutError(f'no Done/Error for "{line}" within {timeout} s; got {ans[-5:]}')

    def close(self):
        self.ser.close()
